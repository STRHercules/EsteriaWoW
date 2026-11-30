-- Rider seat offsets per mount display (src/BattlemonRide.cpp, the addon's Ride Fitter), in the mount model's units on
-- top of its attachment 0. tools/stage_ride_mounts.py bakes them into the models and zeroes them.
CREATE TABLE IF NOT EXISTS `battlemon_ride_seat` (
  `display` INT UNSIGNED NOT NULL,
  `x` FLOAT NOT NULL DEFAULT 0,
  `y` FLOAT NOT NULL DEFAULT 0,
  `z` FLOAT NOT NULL DEFAULT 0,
  `author` VARCHAR(64) NOT NULL DEFAULT '',
  `updated` INT UNSIGNED NOT NULL DEFAULT 0,
  PRIMARY KEY (`display`)
) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4;
