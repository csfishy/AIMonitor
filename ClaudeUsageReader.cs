using System.Globalization;
using System.Net;
using System.Net.Http;
using System.Net.Http.Headers;
using System.Text.Json;

namespace CodexUsageTray;

internal sealed class ClaudeUsageException(string message, bool canKeepPrevious = false, bool canRenew = false)
    : Exception(message)
{
    internal bool CanKeepPrevious { get; } = canKeepPrevious;

    /// <summary>The Claude Code CLI may fix this by renewing its saved sign-in.</summary>
    internal bool CanRenew { get; } = canRenew;
}

internal sealed class ClaudeUsageReader : IDisposable
{
    private static readonly Uri UsageUri = new("https://api.anthropic.com/api/oauth/usage");
    private const string SignInMessage = "Sign in again in Claude Code, then refresh.";
    internal const string ExpiredMessage = "Open Claude Code to renew access, then retry.";
    private static readonly TimeSpan RenewalInterval = TimeSpan.FromMinutes(15);
    private readonly HttpClient _http;
    private readonly string _credentialsPath;
    private readonly Func<CancellationToken, Task<bool>>? _renew;
    private DateTimeOffset _retryAfter;
    private DateTimeOffset _nextRenewal;

    /// <param name="renew">Asks the Claude Code CLI to renew its sign-in; null disables renewal.</param>
    internal ClaudeUsageReader(string? configDirectory = null, HttpMessageHandler? handler = null,
        Func<CancellationToken, Task<bool>>? renew = null)
    {
        _renew = renew;
        configDirectory ??= ClaudeTaskReader.GetConfigDirectory();
        _credentialsPath = Path.Combine(configDirectory, ".credentials.json");
        _http = new HttpClient(handler ?? new HttpClientHandler { AllowAutoRedirect = false })
        {
            Timeout = TimeSpan.FromSeconds(12),
        };
    }

    internal async Task<UsageSnapshot> FetchAsync(CancellationToken cancellationToken)
    {
        if (_retryAfter > DateTimeOffset.UtcNow)
        {
            throw Throttled();
        }

        try
        {
            return await QueryAsync(cancellationToken).ConfigureAwait(false);
        }
        catch (ClaudeUsageException exception) when (exception.CanRenew && _renew != null
            && DateTimeOffset.UtcNow >= _nextRenewal)
        {
            // Let Claude Code renew its own sign-in, then read the new token once.
            _nextRenewal = DateTimeOffset.UtcNow + RenewalInterval;
            if (!await _renew(cancellationToken).ConfigureAwait(false))
            {
                throw;
            }

            return await QueryAsync(cancellationToken).ConfigureAwait(false);
        }
    }

    private async Task<UsageSnapshot> QueryAsync(CancellationToken cancellationToken)
    {
        string token = await ReadAccessTokenAsync(cancellationToken).ConfigureAwait(false);
        using HttpRequestMessage request = new(HttpMethod.Get, UsageUri);
        request.Headers.Authorization = new AuthenticationHeaderValue("Bearer", token);
        request.Headers.Add("anthropic-beta", "oauth-2025-04-20");
        request.Headers.Accept.Add(new MediaTypeWithQualityHeaderValue("application/json"));

        try
        {
            using HttpResponseMessage response = await _http.SendAsync(request, cancellationToken)
                .ConfigureAwait(false);
            if (response.StatusCode is HttpStatusCode.Unauthorized or HttpStatusCode.Forbidden)
            {
                // The token may have been replaced or revoked before its stated expiry.
                throw new ClaudeUsageException(SignInMessage, canRenew: true);
            }

            if (response.StatusCode == HttpStatusCode.TooManyRequests)
            {
                DateTimeOffset now = DateTimeOffset.UtcNow;
                RetryConditionHeaderValue? retry = response.Headers.RetryAfter;
                DateTimeOffset earliest = now.AddMinutes(5);
                DateTimeOffset requested = retry?.Date ?? now.Add(retry?.Delta ?? TimeSpan.Zero);
                _retryAfter = requested > earliest ? requested : earliest;
                throw Throttled();
            }

            if (!response.IsSuccessStatusCode)
            {
                throw new ClaudeUsageException($"Claude quota request failed (HTTP {(int)response.StatusCode}).",
                    canKeepPrevious: true);
            }

            await using Stream stream = await response.Content.ReadAsStreamAsync(cancellationToken)
                .ConfigureAwait(false);
            using JsonDocument result = await JsonDocument.ParseAsync(stream, cancellationToken: cancellationToken)
                .ConfigureAwait(false);
            return ParseUsage(result.RootElement, DateTimeOffset.Now);
        }
        catch (OperationCanceledException) when (!cancellationToken.IsCancellationRequested)
        {
            throw new ClaudeUsageException("Claude quota request timed out.", canKeepPrevious: true);
        }
        catch (Exception exception) when (exception is HttpRequestException or IOException or JsonException)
        {
            throw new ClaudeUsageException("Claude quota could not be read. Try refreshing later.",
                canKeepPrevious: true);
        }
    }

    private async Task<string> ReadAccessTokenAsync(CancellationToken cancellationToken)
    {
        try
        {
            await using FileStream file = new(_credentialsPath, FileMode.Open, FileAccess.Read,
                FileShare.ReadWrite | FileShare.Delete, bufferSize: 4096, FileOptions.Asynchronous);
            using JsonDocument credentials = await JsonDocument.ParseAsync(file, cancellationToken: cancellationToken)
                .ConfigureAwait(false);
            JsonElement oauth = Property(credentials.RootElement, "claudeAiOauth");
            JsonElement token = Property(oauth, "accessToken");
            JsonElement expiry = Property(oauth, "expiresAt");
            if (token.ValueKind != JsonValueKind.String || string.IsNullOrWhiteSpace(token.GetString()))
            {
                throw new ClaudeUsageException(SignInMessage);
            }

            if (expiry.ValueKind == JsonValueKind.Number && expiry.TryGetInt64(out long milliseconds)
                && milliseconds <= DateTimeOffset.UtcNow.ToUnixTimeMilliseconds())
            {
                // Keep the last reading until its window resets; only the sign-in needs renewing.
                throw new ClaudeUsageException(ExpiredMessage, canKeepPrevious: true, canRenew: true);
            }

            string accessToken = token.GetString()!;
            if (accessToken.Any(char.IsWhiteSpace) || accessToken.Any(char.IsControl))
            {
                throw new ClaudeUsageException(SignInMessage);
            }

            return accessToken;
        }
        catch (Exception exception) when (exception is FileNotFoundException or DirectoryNotFoundException)
        {
            throw new ClaudeUsageException("Sign in to Claude Code to show Claude quota.");
        }
        catch (Exception exception) when (exception is IOException or UnauthorizedAccessException or JsonException
            or ArgumentException)
        {
            throw new ClaudeUsageException("Claude Code sign-in could not be read. Try refreshing.",
                canKeepPrevious: true);
        }
    }

    internal static UsageSnapshot ParseUsage(JsonElement payload, DateTimeOffset refreshedAt)
    {
        LimitReading fiveHour = ReadWindow(Property(payload, "five_hour"));
        LimitReading weekly = ReadWindow(Property(payload, "seven_day"));
        return fiveHour.State == LimitState.Unavailable && weekly.State == LimitState.Unavailable
            ? new UsageSnapshot(fiveHour, weekly, refreshedAt, "Claude did not report subscription quota.")
            : new UsageSnapshot(fiveHour, weekly, refreshedAt, null);
    }

    private static LimitReading ReadWindow(JsonElement window)
    {
        JsonElement utilization = Property(window, "utilization");
        if (utilization.ValueKind != JsonValueKind.Number || !utilization.TryGetDouble(out double used)
            || !double.IsFinite(used))
        {
            return new LimitReading(LimitState.Unavailable, null, null);
        }

        JsonElement reset = Property(window, "resets_at");
        DateTimeOffset? resetAt = reset.ValueKind == JsonValueKind.String
            && DateTimeOffset.TryParse(reset.GetString(), CultureInfo.InvariantCulture,
                DateTimeStyles.AssumeUniversal, out DateTimeOffset time) ? time : null;
        return new LimitReading(LimitState.Available, (int)Math.Floor(100 - Math.Clamp(used, 0, 100)), resetAt);
    }

    private ClaudeUsageException Throttled() =>
        new($"Claude is rate-limiting quota checks. Retry after {_retryAfter.ToLocalTime():MM/dd HH:mm}.",
            canKeepPrevious: true);

    private static JsonElement Property(JsonElement element, string name) =>
        element.ValueKind == JsonValueKind.Object && element.TryGetProperty(name, out JsonElement property)
            ? property : default;

    public void Dispose() => _http.Dispose();
}
