-- Keys may cost an item (a season currency) instead of copper; 0 keeps copper.
ALTER TABLE `esteria_crate_key` ADD COLUMN `currency` INT UNSIGNED NOT NULL DEFAULT 0 AFTER `max_per_purchase`;
