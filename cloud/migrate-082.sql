-- Existing 0.8.1 databases only. Fresh installs use schema.sql.
ALTER TABLE submissions ADD COLUMN feedback TEXT NOT NULL DEFAULT '' CHECK(length(feedback)<=300);
