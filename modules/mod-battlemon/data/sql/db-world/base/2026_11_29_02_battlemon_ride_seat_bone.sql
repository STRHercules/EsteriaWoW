-- The bone a Ride Fitter seat hangs from (-1: the bone of the mesh nearest the seat).
DROP PROCEDURE IF EXISTS battlemon_ride_seat_bone;
DELIMITER //
CREATE PROCEDURE battlemon_ride_seat_bone()
BEGIN
  IF NOT EXISTS (SELECT 1 FROM information_schema.COLUMNS WHERE TABLE_SCHEMA = DATABASE()
                 AND TABLE_NAME = 'battlemon_ride_seat' AND COLUMN_NAME = 'bone') THEN
    ALTER TABLE battlemon_ride_seat ADD COLUMN `bone` INT NOT NULL DEFAULT -1 AFTER `z`;
  END IF;
END//
DELIMITER ;
CALL battlemon_ride_seat_bone();
DROP PROCEDURE battlemon_ride_seat_bone;
