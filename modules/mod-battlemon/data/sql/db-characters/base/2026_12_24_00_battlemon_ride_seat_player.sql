-- Rider seats a player set for themselves (Ride Fitter, /bm ridefit), shown to everyone; battlemon_ride_seat (world)
-- holds the defaults that GMs set. Offsets are in the mount model's units from its attachment 0.
CREATE TABLE IF NOT EXISTS `battlemon_ride_seat_player` (
    `guid` INT UNSIGNED NOT NULL,
    `display` INT UNSIGNED NOT NULL,
    `x` FLOAT NOT NULL DEFAULT 0,
    `y` FLOAT NOT NULL DEFAULT 0,
    `z` FLOAT NOT NULL DEFAULT 0,
    `bone` INT NOT NULL DEFAULT -1,
    PRIMARY KEY (`guid`, `display`)
) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4;
