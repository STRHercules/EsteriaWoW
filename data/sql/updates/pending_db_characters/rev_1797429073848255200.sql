-- One deployed ship per captain. Packing removes only the berth.
CREATE TABLE IF NOT EXISTS seamless_ship_berth (
  guid INT UNSIGNED NOT NULL,
  hull INT UNSIGNED NOT NULL,
  map_id INT UNSIGNED NOT NULL,
  phase_mask INT UNSIGNED NOT NULL,
  x FLOAT NOT NULL,
  y FLOAT NOT NULL,
  z FLOAT NOT NULL,
  facing FLOAT NOT NULL,
  PRIMARY KEY (guid)
) ENGINE=InnoDB;

CREATE TABLE IF NOT EXISTS seamless_ship_name (
  guid INT UNSIGNED NOT NULL,
  hull INT UNSIGNED NOT NULL,
  name VARCHAR(24) NOT NULL,
  revision INT UNSIGNED NOT NULL,
  PRIMARY KEY (guid, hull)
) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4;
