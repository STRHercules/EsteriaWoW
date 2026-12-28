-- Launcher sign-ins, kept across realm restarts (mod-launcher-api). The token is stored hashed; the verifier is the
-- account's at sign-in, so a password change ends the session.
CREATE TABLE IF NOT EXISTS `launcher_session` (
  `token_hash` CHAR(64) NOT NULL,
  `account` INT UNSIGNED NOT NULL,
  `verifier` BINARY(32) NOT NULL,
  `expires` BIGINT UNSIGNED NOT NULL,
  PRIMARY KEY (`token_hash`),
  KEY `idx_account` (`account`)
) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4 COLLATE=utf8mb4_unicode_ci;
