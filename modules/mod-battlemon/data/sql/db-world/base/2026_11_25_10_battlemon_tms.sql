-- TMs and HMs (acore_world), written by tools/gen_tm_items.py from src/BattlemonTms.h: each machine is
-- named after the move it teaches, takes that move's description, and is sold in the shop. Machines are
-- never used up. Safe to run repeatedly.

UPDATE `battlemon_items` i JOIN `battlemon_moves` m ON m.`internal_name` = 'FOCUSPUNCH'
  SET i.`name` = CONCAT('TM01 ', m.`name`), i.`name_plural` = CONCAT('TM01 ', m.`name`),
    i.`description` = CONCAT('Teaches ', m.`name`, '. ', COALESCE(m.`description`, ''))
  WHERE i.`internal_name` = 'TM01';
UPDATE `battlemon_items` i JOIN `battlemon_moves` m ON m.`internal_name` = 'DRAGONCLAW'
  SET i.`name` = CONCAT('TM02 ', m.`name`), i.`name_plural` = CONCAT('TM02 ', m.`name`),
    i.`description` = CONCAT('Teaches ', m.`name`, '. ', COALESCE(m.`description`, ''))
  WHERE i.`internal_name` = 'TM02';
UPDATE `battlemon_items` i JOIN `battlemon_moves` m ON m.`internal_name` = 'WATERPULSE'
  SET i.`name` = CONCAT('TM03 ', m.`name`), i.`name_plural` = CONCAT('TM03 ', m.`name`),
    i.`description` = CONCAT('Teaches ', m.`name`, '. ', COALESCE(m.`description`, ''))
  WHERE i.`internal_name` = 'TM03';
UPDATE `battlemon_items` i JOIN `battlemon_moves` m ON m.`internal_name` = 'CALMMIND'
  SET i.`name` = CONCAT('TM04 ', m.`name`), i.`name_plural` = CONCAT('TM04 ', m.`name`),
    i.`description` = CONCAT('Teaches ', m.`name`, '. ', COALESCE(m.`description`, ''))
  WHERE i.`internal_name` = 'TM04';
UPDATE `battlemon_items` i JOIN `battlemon_moves` m ON m.`internal_name` = 'ROAR'
  SET i.`name` = CONCAT('TM05 ', m.`name`), i.`name_plural` = CONCAT('TM05 ', m.`name`),
    i.`description` = CONCAT('Teaches ', m.`name`, '. ', COALESCE(m.`description`, ''))
  WHERE i.`internal_name` = 'TM05';
UPDATE `battlemon_items` i JOIN `battlemon_moves` m ON m.`internal_name` = 'TOXIC'
  SET i.`name` = CONCAT('TM06 ', m.`name`), i.`name_plural` = CONCAT('TM06 ', m.`name`),
    i.`description` = CONCAT('Teaches ', m.`name`, '. ', COALESCE(m.`description`, ''))
  WHERE i.`internal_name` = 'TM06';
UPDATE `battlemon_items` i JOIN `battlemon_moves` m ON m.`internal_name` = 'HAIL'
  SET i.`name` = CONCAT('TM07 ', m.`name`), i.`name_plural` = CONCAT('TM07 ', m.`name`),
    i.`description` = CONCAT('Teaches ', m.`name`, '. ', COALESCE(m.`description`, ''))
  WHERE i.`internal_name` = 'TM07';
UPDATE `battlemon_items` i JOIN `battlemon_moves` m ON m.`internal_name` = 'BULKUP'
  SET i.`name` = CONCAT('TM08 ', m.`name`), i.`name_plural` = CONCAT('TM08 ', m.`name`),
    i.`description` = CONCAT('Teaches ', m.`name`, '. ', COALESCE(m.`description`, ''))
  WHERE i.`internal_name` = 'TM08';
UPDATE `battlemon_items` i JOIN `battlemon_moves` m ON m.`internal_name` = 'BULLETSEED'
  SET i.`name` = CONCAT('TM09 ', m.`name`), i.`name_plural` = CONCAT('TM09 ', m.`name`),
    i.`description` = CONCAT('Teaches ', m.`name`, '. ', COALESCE(m.`description`, ''))
  WHERE i.`internal_name` = 'TM09';
UPDATE `battlemon_items` i JOIN `battlemon_moves` m ON m.`internal_name` = 'HIDDENPOWER'
  SET i.`name` = CONCAT('TM10 ', m.`name`), i.`name_plural` = CONCAT('TM10 ', m.`name`),
    i.`description` = CONCAT('Teaches ', m.`name`, '. ', COALESCE(m.`description`, ''))
  WHERE i.`internal_name` = 'TM10';
UPDATE `battlemon_items` i JOIN `battlemon_moves` m ON m.`internal_name` = 'SUNNYDAY'
  SET i.`name` = CONCAT('TM11 ', m.`name`), i.`name_plural` = CONCAT('TM11 ', m.`name`),
    i.`description` = CONCAT('Teaches ', m.`name`, '. ', COALESCE(m.`description`, ''))
  WHERE i.`internal_name` = 'TM11';
UPDATE `battlemon_items` i JOIN `battlemon_moves` m ON m.`internal_name` = 'TAUNT'
  SET i.`name` = CONCAT('TM12 ', m.`name`), i.`name_plural` = CONCAT('TM12 ', m.`name`),
    i.`description` = CONCAT('Teaches ', m.`name`, '. ', COALESCE(m.`description`, ''))
  WHERE i.`internal_name` = 'TM12';
UPDATE `battlemon_items` i JOIN `battlemon_moves` m ON m.`internal_name` = 'ICEBEAM'
  SET i.`name` = CONCAT('TM13 ', m.`name`), i.`name_plural` = CONCAT('TM13 ', m.`name`),
    i.`description` = CONCAT('Teaches ', m.`name`, '. ', COALESCE(m.`description`, ''))
  WHERE i.`internal_name` = 'TM13';
UPDATE `battlemon_items` i JOIN `battlemon_moves` m ON m.`internal_name` = 'BLIZZARD'
  SET i.`name` = CONCAT('TM14 ', m.`name`), i.`name_plural` = CONCAT('TM14 ', m.`name`),
    i.`description` = CONCAT('Teaches ', m.`name`, '. ', COALESCE(m.`description`, ''))
  WHERE i.`internal_name` = 'TM14';
UPDATE `battlemon_items` i JOIN `battlemon_moves` m ON m.`internal_name` = 'HYPERBEAM'
  SET i.`name` = CONCAT('TM15 ', m.`name`), i.`name_plural` = CONCAT('TM15 ', m.`name`),
    i.`description` = CONCAT('Teaches ', m.`name`, '. ', COALESCE(m.`description`, ''))
  WHERE i.`internal_name` = 'TM15';
UPDATE `battlemon_items` i JOIN `battlemon_moves` m ON m.`internal_name` = 'LIGHTSCREEN'
  SET i.`name` = CONCAT('TM16 ', m.`name`), i.`name_plural` = CONCAT('TM16 ', m.`name`),
    i.`description` = CONCAT('Teaches ', m.`name`, '. ', COALESCE(m.`description`, ''))
  WHERE i.`internal_name` = 'TM16';
UPDATE `battlemon_items` i JOIN `battlemon_moves` m ON m.`internal_name` = 'PROTECT'
  SET i.`name` = CONCAT('TM17 ', m.`name`), i.`name_plural` = CONCAT('TM17 ', m.`name`),
    i.`description` = CONCAT('Teaches ', m.`name`, '. ', COALESCE(m.`description`, ''))
  WHERE i.`internal_name` = 'TM17';
UPDATE `battlemon_items` i JOIN `battlemon_moves` m ON m.`internal_name` = 'RAINDANCE'
  SET i.`name` = CONCAT('TM18 ', m.`name`), i.`name_plural` = CONCAT('TM18 ', m.`name`),
    i.`description` = CONCAT('Teaches ', m.`name`, '. ', COALESCE(m.`description`, ''))
  WHERE i.`internal_name` = 'TM18';
UPDATE `battlemon_items` i JOIN `battlemon_moves` m ON m.`internal_name` = 'GIGADRAIN'
  SET i.`name` = CONCAT('TM19 ', m.`name`), i.`name_plural` = CONCAT('TM19 ', m.`name`),
    i.`description` = CONCAT('Teaches ', m.`name`, '. ', COALESCE(m.`description`, ''))
  WHERE i.`internal_name` = 'TM19';
UPDATE `battlemon_items` i JOIN `battlemon_moves` m ON m.`internal_name` = 'SAFEGUARD'
  SET i.`name` = CONCAT('TM20 ', m.`name`), i.`name_plural` = CONCAT('TM20 ', m.`name`),
    i.`description` = CONCAT('Teaches ', m.`name`, '. ', COALESCE(m.`description`, ''))
  WHERE i.`internal_name` = 'TM20';
UPDATE `battlemon_items` i JOIN `battlemon_moves` m ON m.`internal_name` = 'FRUSTRATION'
  SET i.`name` = CONCAT('TM21 ', m.`name`), i.`name_plural` = CONCAT('TM21 ', m.`name`),
    i.`description` = CONCAT('Teaches ', m.`name`, '. ', COALESCE(m.`description`, ''))
  WHERE i.`internal_name` = 'TM21';
UPDATE `battlemon_items` i JOIN `battlemon_moves` m ON m.`internal_name` = 'SOLARBEAM'
  SET i.`name` = CONCAT('TM22 ', m.`name`), i.`name_plural` = CONCAT('TM22 ', m.`name`),
    i.`description` = CONCAT('Teaches ', m.`name`, '. ', COALESCE(m.`description`, ''))
  WHERE i.`internal_name` = 'TM22';
UPDATE `battlemon_items` i JOIN `battlemon_moves` m ON m.`internal_name` = 'IRONTAIL'
  SET i.`name` = CONCAT('TM23 ', m.`name`), i.`name_plural` = CONCAT('TM23 ', m.`name`),
    i.`description` = CONCAT('Teaches ', m.`name`, '. ', COALESCE(m.`description`, ''))
  WHERE i.`internal_name` = 'TM23';
UPDATE `battlemon_items` i JOIN `battlemon_moves` m ON m.`internal_name` = 'THUNDERBOLT'
  SET i.`name` = CONCAT('TM24 ', m.`name`), i.`name_plural` = CONCAT('TM24 ', m.`name`),
    i.`description` = CONCAT('Teaches ', m.`name`, '. ', COALESCE(m.`description`, ''))
  WHERE i.`internal_name` = 'TM24';
UPDATE `battlemon_items` i JOIN `battlemon_moves` m ON m.`internal_name` = 'THUNDER'
  SET i.`name` = CONCAT('TM25 ', m.`name`), i.`name_plural` = CONCAT('TM25 ', m.`name`),
    i.`description` = CONCAT('Teaches ', m.`name`, '. ', COALESCE(m.`description`, ''))
  WHERE i.`internal_name` = 'TM25';
UPDATE `battlemon_items` i JOIN `battlemon_moves` m ON m.`internal_name` = 'EARTHQUAKE'
  SET i.`name` = CONCAT('TM26 ', m.`name`), i.`name_plural` = CONCAT('TM26 ', m.`name`),
    i.`description` = CONCAT('Teaches ', m.`name`, '. ', COALESCE(m.`description`, ''))
  WHERE i.`internal_name` = 'TM26';
UPDATE `battlemon_items` i JOIN `battlemon_moves` m ON m.`internal_name` = 'RETURN'
  SET i.`name` = CONCAT('TM27 ', m.`name`), i.`name_plural` = CONCAT('TM27 ', m.`name`),
    i.`description` = CONCAT('Teaches ', m.`name`, '. ', COALESCE(m.`description`, ''))
  WHERE i.`internal_name` = 'TM27';
UPDATE `battlemon_items` i JOIN `battlemon_moves` m ON m.`internal_name` = 'DIG'
  SET i.`name` = CONCAT('TM28 ', m.`name`), i.`name_plural` = CONCAT('TM28 ', m.`name`),
    i.`description` = CONCAT('Teaches ', m.`name`, '. ', COALESCE(m.`description`, ''))
  WHERE i.`internal_name` = 'TM28';
UPDATE `battlemon_items` i JOIN `battlemon_moves` m ON m.`internal_name` = 'PSYCHIC'
  SET i.`name` = CONCAT('TM29 ', m.`name`), i.`name_plural` = CONCAT('TM29 ', m.`name`),
    i.`description` = CONCAT('Teaches ', m.`name`, '. ', COALESCE(m.`description`, ''))
  WHERE i.`internal_name` = 'TM29';
UPDATE `battlemon_items` i JOIN `battlemon_moves` m ON m.`internal_name` = 'SHADOWBALL'
  SET i.`name` = CONCAT('TM30 ', m.`name`), i.`name_plural` = CONCAT('TM30 ', m.`name`),
    i.`description` = CONCAT('Teaches ', m.`name`, '. ', COALESCE(m.`description`, ''))
  WHERE i.`internal_name` = 'TM30';
UPDATE `battlemon_items` i JOIN `battlemon_moves` m ON m.`internal_name` = 'BRICKBREAK'
  SET i.`name` = CONCAT('TM31 ', m.`name`), i.`name_plural` = CONCAT('TM31 ', m.`name`),
    i.`description` = CONCAT('Teaches ', m.`name`, '. ', COALESCE(m.`description`, ''))
  WHERE i.`internal_name` = 'TM31';
UPDATE `battlemon_items` i JOIN `battlemon_moves` m ON m.`internal_name` = 'DOUBLETEAM'
  SET i.`name` = CONCAT('TM32 ', m.`name`), i.`name_plural` = CONCAT('TM32 ', m.`name`),
    i.`description` = CONCAT('Teaches ', m.`name`, '. ', COALESCE(m.`description`, ''))
  WHERE i.`internal_name` = 'TM32';
UPDATE `battlemon_items` i JOIN `battlemon_moves` m ON m.`internal_name` = 'REFLECT'
  SET i.`name` = CONCAT('TM33 ', m.`name`), i.`name_plural` = CONCAT('TM33 ', m.`name`),
    i.`description` = CONCAT('Teaches ', m.`name`, '. ', COALESCE(m.`description`, ''))
  WHERE i.`internal_name` = 'TM33';
UPDATE `battlemon_items` i JOIN `battlemon_moves` m ON m.`internal_name` = 'SHOCKWAVE'
  SET i.`name` = CONCAT('TM34 ', m.`name`), i.`name_plural` = CONCAT('TM34 ', m.`name`),
    i.`description` = CONCAT('Teaches ', m.`name`, '. ', COALESCE(m.`description`, ''))
  WHERE i.`internal_name` = 'TM34';
UPDATE `battlemon_items` i JOIN `battlemon_moves` m ON m.`internal_name` = 'FLAMETHROWER'
  SET i.`name` = CONCAT('TM35 ', m.`name`), i.`name_plural` = CONCAT('TM35 ', m.`name`),
    i.`description` = CONCAT('Teaches ', m.`name`, '. ', COALESCE(m.`description`, ''))
  WHERE i.`internal_name` = 'TM35';
UPDATE `battlemon_items` i JOIN `battlemon_moves` m ON m.`internal_name` = 'SLUDGEBOMB'
  SET i.`name` = CONCAT('TM36 ', m.`name`), i.`name_plural` = CONCAT('TM36 ', m.`name`),
    i.`description` = CONCAT('Teaches ', m.`name`, '. ', COALESCE(m.`description`, ''))
  WHERE i.`internal_name` = 'TM36';
UPDATE `battlemon_items` i JOIN `battlemon_moves` m ON m.`internal_name` = 'SANDSTORM'
  SET i.`name` = CONCAT('TM37 ', m.`name`), i.`name_plural` = CONCAT('TM37 ', m.`name`),
    i.`description` = CONCAT('Teaches ', m.`name`, '. ', COALESCE(m.`description`, ''))
  WHERE i.`internal_name` = 'TM37';
UPDATE `battlemon_items` i JOIN `battlemon_moves` m ON m.`internal_name` = 'FIREBLAST'
  SET i.`name` = CONCAT('TM38 ', m.`name`), i.`name_plural` = CONCAT('TM38 ', m.`name`),
    i.`description` = CONCAT('Teaches ', m.`name`, '. ', COALESCE(m.`description`, ''))
  WHERE i.`internal_name` = 'TM38';
UPDATE `battlemon_items` i JOIN `battlemon_moves` m ON m.`internal_name` = 'ROCKTOMB'
  SET i.`name` = CONCAT('TM39 ', m.`name`), i.`name_plural` = CONCAT('TM39 ', m.`name`),
    i.`description` = CONCAT('Teaches ', m.`name`, '. ', COALESCE(m.`description`, ''))
  WHERE i.`internal_name` = 'TM39';
UPDATE `battlemon_items` i JOIN `battlemon_moves` m ON m.`internal_name` = 'AERIALACE'
  SET i.`name` = CONCAT('TM40 ', m.`name`), i.`name_plural` = CONCAT('TM40 ', m.`name`),
    i.`description` = CONCAT('Teaches ', m.`name`, '. ', COALESCE(m.`description`, ''))
  WHERE i.`internal_name` = 'TM40';
UPDATE `battlemon_items` i JOIN `battlemon_moves` m ON m.`internal_name` = 'TORMENT'
  SET i.`name` = CONCAT('TM41 ', m.`name`), i.`name_plural` = CONCAT('TM41 ', m.`name`),
    i.`description` = CONCAT('Teaches ', m.`name`, '. ', COALESCE(m.`description`, ''))
  WHERE i.`internal_name` = 'TM41';
UPDATE `battlemon_items` i JOIN `battlemon_moves` m ON m.`internal_name` = 'FACADE'
  SET i.`name` = CONCAT('TM42 ', m.`name`), i.`name_plural` = CONCAT('TM42 ', m.`name`),
    i.`description` = CONCAT('Teaches ', m.`name`, '. ', COALESCE(m.`description`, ''))
  WHERE i.`internal_name` = 'TM42';
UPDATE `battlemon_items` i JOIN `battlemon_moves` m ON m.`internal_name` = 'SECRETPOWER'
  SET i.`name` = CONCAT('TM43 ', m.`name`), i.`name_plural` = CONCAT('TM43 ', m.`name`),
    i.`description` = CONCAT('Teaches ', m.`name`, '. ', COALESCE(m.`description`, ''))
  WHERE i.`internal_name` = 'TM43';
UPDATE `battlemon_items` i JOIN `battlemon_moves` m ON m.`internal_name` = 'REST'
  SET i.`name` = CONCAT('TM44 ', m.`name`), i.`name_plural` = CONCAT('TM44 ', m.`name`),
    i.`description` = CONCAT('Teaches ', m.`name`, '. ', COALESCE(m.`description`, ''))
  WHERE i.`internal_name` = 'TM44';
UPDATE `battlemon_items` i JOIN `battlemon_moves` m ON m.`internal_name` = 'ATTRACT'
  SET i.`name` = CONCAT('TM45 ', m.`name`), i.`name_plural` = CONCAT('TM45 ', m.`name`),
    i.`description` = CONCAT('Teaches ', m.`name`, '. ', COALESCE(m.`description`, ''))
  WHERE i.`internal_name` = 'TM45';
UPDATE `battlemon_items` i JOIN `battlemon_moves` m ON m.`internal_name` = 'THIEF'
  SET i.`name` = CONCAT('TM46 ', m.`name`), i.`name_plural` = CONCAT('TM46 ', m.`name`),
    i.`description` = CONCAT('Teaches ', m.`name`, '. ', COALESCE(m.`description`, ''))
  WHERE i.`internal_name` = 'TM46';
UPDATE `battlemon_items` i JOIN `battlemon_moves` m ON m.`internal_name` = 'STEELWING'
  SET i.`name` = CONCAT('TM47 ', m.`name`), i.`name_plural` = CONCAT('TM47 ', m.`name`),
    i.`description` = CONCAT('Teaches ', m.`name`, '. ', COALESCE(m.`description`, ''))
  WHERE i.`internal_name` = 'TM47';
UPDATE `battlemon_items` i JOIN `battlemon_moves` m ON m.`internal_name` = 'SKILLSWAP'
  SET i.`name` = CONCAT('TM48 ', m.`name`), i.`name_plural` = CONCAT('TM48 ', m.`name`),
    i.`description` = CONCAT('Teaches ', m.`name`, '. ', COALESCE(m.`description`, ''))
  WHERE i.`internal_name` = 'TM48';
UPDATE `battlemon_items` i JOIN `battlemon_moves` m ON m.`internal_name` = 'SNATCH'
  SET i.`name` = CONCAT('TM49 ', m.`name`), i.`name_plural` = CONCAT('TM49 ', m.`name`),
    i.`description` = CONCAT('Teaches ', m.`name`, '. ', COALESCE(m.`description`, ''))
  WHERE i.`internal_name` = 'TM49';
UPDATE `battlemon_items` i JOIN `battlemon_moves` m ON m.`internal_name` = 'OVERHEAT'
  SET i.`name` = CONCAT('TM50 ', m.`name`), i.`name_plural` = CONCAT('TM50 ', m.`name`),
    i.`description` = CONCAT('Teaches ', m.`name`, '. ', COALESCE(m.`description`, ''))
  WHERE i.`internal_name` = 'TM50';
UPDATE `battlemon_items` i JOIN `battlemon_moves` m ON m.`internal_name` = 'ROOST'
  SET i.`name` = CONCAT('TM51 ', m.`name`), i.`name_plural` = CONCAT('TM51 ', m.`name`),
    i.`description` = CONCAT('Teaches ', m.`name`, '. ', COALESCE(m.`description`, ''))
  WHERE i.`internal_name` = 'TM51';
UPDATE `battlemon_items` i JOIN `battlemon_moves` m ON m.`internal_name` = 'FOCUSBLAST'
  SET i.`name` = CONCAT('TM52 ', m.`name`), i.`name_plural` = CONCAT('TM52 ', m.`name`),
    i.`description` = CONCAT('Teaches ', m.`name`, '. ', COALESCE(m.`description`, ''))
  WHERE i.`internal_name` = 'TM52';
UPDATE `battlemon_items` i JOIN `battlemon_moves` m ON m.`internal_name` = 'ENERGYBALL'
  SET i.`name` = CONCAT('TM53 ', m.`name`), i.`name_plural` = CONCAT('TM53 ', m.`name`),
    i.`description` = CONCAT('Teaches ', m.`name`, '. ', COALESCE(m.`description`, ''))
  WHERE i.`internal_name` = 'TM53';
UPDATE `battlemon_items` i JOIN `battlemon_moves` m ON m.`internal_name` = 'FALSESWIPE'
  SET i.`name` = CONCAT('TM54 ', m.`name`), i.`name_plural` = CONCAT('TM54 ', m.`name`),
    i.`description` = CONCAT('Teaches ', m.`name`, '. ', COALESCE(m.`description`, ''))
  WHERE i.`internal_name` = 'TM54';
UPDATE `battlemon_items` i JOIN `battlemon_moves` m ON m.`internal_name` = 'BRINE'
  SET i.`name` = CONCAT('TM55 ', m.`name`), i.`name_plural` = CONCAT('TM55 ', m.`name`),
    i.`description` = CONCAT('Teaches ', m.`name`, '. ', COALESCE(m.`description`, ''))
  WHERE i.`internal_name` = 'TM55';
UPDATE `battlemon_items` i JOIN `battlemon_moves` m ON m.`internal_name` = 'FLING'
  SET i.`name` = CONCAT('TM56 ', m.`name`), i.`name_plural` = CONCAT('TM56 ', m.`name`),
    i.`description` = CONCAT('Teaches ', m.`name`, '. ', COALESCE(m.`description`, ''))
  WHERE i.`internal_name` = 'TM56';
UPDATE `battlemon_items` i JOIN `battlemon_moves` m ON m.`internal_name` = 'CHARGEBEAM'
  SET i.`name` = CONCAT('TM57 ', m.`name`), i.`name_plural` = CONCAT('TM57 ', m.`name`),
    i.`description` = CONCAT('Teaches ', m.`name`, '. ', COALESCE(m.`description`, ''))
  WHERE i.`internal_name` = 'TM57';
UPDATE `battlemon_items` i JOIN `battlemon_moves` m ON m.`internal_name` = 'ENDURE'
  SET i.`name` = CONCAT('TM58 ', m.`name`), i.`name_plural` = CONCAT('TM58 ', m.`name`),
    i.`description` = CONCAT('Teaches ', m.`name`, '. ', COALESCE(m.`description`, ''))
  WHERE i.`internal_name` = 'TM58';
UPDATE `battlemon_items` i JOIN `battlemon_moves` m ON m.`internal_name` = 'DRAGONPULSE'
  SET i.`name` = CONCAT('TM59 ', m.`name`), i.`name_plural` = CONCAT('TM59 ', m.`name`),
    i.`description` = CONCAT('Teaches ', m.`name`, '. ', COALESCE(m.`description`, ''))
  WHERE i.`internal_name` = 'TM59';
UPDATE `battlemon_items` i JOIN `battlemon_moves` m ON m.`internal_name` = 'DRAINPUNCH'
  SET i.`name` = CONCAT('TM60 ', m.`name`), i.`name_plural` = CONCAT('TM60 ', m.`name`),
    i.`description` = CONCAT('Teaches ', m.`name`, '. ', COALESCE(m.`description`, ''))
  WHERE i.`internal_name` = 'TM60';
UPDATE `battlemon_items` i JOIN `battlemon_moves` m ON m.`internal_name` = 'WILLOWISP'
  SET i.`name` = CONCAT('TM61 ', m.`name`), i.`name_plural` = CONCAT('TM61 ', m.`name`),
    i.`description` = CONCAT('Teaches ', m.`name`, '. ', COALESCE(m.`description`, ''))
  WHERE i.`internal_name` = 'TM61';
UPDATE `battlemon_items` i JOIN `battlemon_moves` m ON m.`internal_name` = 'SILVERWIND'
  SET i.`name` = CONCAT('TM62 ', m.`name`), i.`name_plural` = CONCAT('TM62 ', m.`name`),
    i.`description` = CONCAT('Teaches ', m.`name`, '. ', COALESCE(m.`description`, ''))
  WHERE i.`internal_name` = 'TM62';
UPDATE `battlemon_items` i JOIN `battlemon_moves` m ON m.`internal_name` = 'EMBARGO'
  SET i.`name` = CONCAT('TM63 ', m.`name`), i.`name_plural` = CONCAT('TM63 ', m.`name`),
    i.`description` = CONCAT('Teaches ', m.`name`, '. ', COALESCE(m.`description`, ''))
  WHERE i.`internal_name` = 'TM63';
UPDATE `battlemon_items` i JOIN `battlemon_moves` m ON m.`internal_name` = 'EXPLOSION'
  SET i.`name` = CONCAT('TM64 ', m.`name`), i.`name_plural` = CONCAT('TM64 ', m.`name`),
    i.`description` = CONCAT('Teaches ', m.`name`, '. ', COALESCE(m.`description`, ''))
  WHERE i.`internal_name` = 'TM64';
UPDATE `battlemon_items` i JOIN `battlemon_moves` m ON m.`internal_name` = 'SHADOWCLAW'
  SET i.`name` = CONCAT('TM65 ', m.`name`), i.`name_plural` = CONCAT('TM65 ', m.`name`),
    i.`description` = CONCAT('Teaches ', m.`name`, '. ', COALESCE(m.`description`, ''))
  WHERE i.`internal_name` = 'TM65';
UPDATE `battlemon_items` i JOIN `battlemon_moves` m ON m.`internal_name` = 'PAYBACK'
  SET i.`name` = CONCAT('TM66 ', m.`name`), i.`name_plural` = CONCAT('TM66 ', m.`name`),
    i.`description` = CONCAT('Teaches ', m.`name`, '. ', COALESCE(m.`description`, ''))
  WHERE i.`internal_name` = 'TM66';
UPDATE `battlemon_items` i JOIN `battlemon_moves` m ON m.`internal_name` = 'RECYCLE'
  SET i.`name` = CONCAT('TM67 ', m.`name`), i.`name_plural` = CONCAT('TM67 ', m.`name`),
    i.`description` = CONCAT('Teaches ', m.`name`, '. ', COALESCE(m.`description`, ''))
  WHERE i.`internal_name` = 'TM67';
UPDATE `battlemon_items` i JOIN `battlemon_moves` m ON m.`internal_name` = 'GIGAIMPACT'
  SET i.`name` = CONCAT('TM68 ', m.`name`), i.`name_plural` = CONCAT('TM68 ', m.`name`),
    i.`description` = CONCAT('Teaches ', m.`name`, '. ', COALESCE(m.`description`, ''))
  WHERE i.`internal_name` = 'TM68';
UPDATE `battlemon_items` i JOIN `battlemon_moves` m ON m.`internal_name` = 'ROCKPOLISH'
  SET i.`name` = CONCAT('TM69 ', m.`name`), i.`name_plural` = CONCAT('TM69 ', m.`name`),
    i.`description` = CONCAT('Teaches ', m.`name`, '. ', COALESCE(m.`description`, ''))
  WHERE i.`internal_name` = 'TM69';
UPDATE `battlemon_items` i JOIN `battlemon_moves` m ON m.`internal_name` = 'FLASH'
  SET i.`name` = CONCAT('TM70 ', m.`name`), i.`name_plural` = CONCAT('TM70 ', m.`name`),
    i.`description` = CONCAT('Teaches ', m.`name`, '. ', COALESCE(m.`description`, ''))
  WHERE i.`internal_name` = 'TM70';
UPDATE `battlemon_items` i JOIN `battlemon_moves` m ON m.`internal_name` = 'STONEEDGE'
  SET i.`name` = CONCAT('TM71 ', m.`name`), i.`name_plural` = CONCAT('TM71 ', m.`name`),
    i.`description` = CONCAT('Teaches ', m.`name`, '. ', COALESCE(m.`description`, ''))
  WHERE i.`internal_name` = 'TM71';
UPDATE `battlemon_items` i JOIN `battlemon_moves` m ON m.`internal_name` = 'AVALANCHE'
  SET i.`name` = CONCAT('TM72 ', m.`name`), i.`name_plural` = CONCAT('TM72 ', m.`name`),
    i.`description` = CONCAT('Teaches ', m.`name`, '. ', COALESCE(m.`description`, ''))
  WHERE i.`internal_name` = 'TM72';
UPDATE `battlemon_items` i JOIN `battlemon_moves` m ON m.`internal_name` = 'THUNDERWAVE'
  SET i.`name` = CONCAT('TM73 ', m.`name`), i.`name_plural` = CONCAT('TM73 ', m.`name`),
    i.`description` = CONCAT('Teaches ', m.`name`, '. ', COALESCE(m.`description`, ''))
  WHERE i.`internal_name` = 'TM73';
UPDATE `battlemon_items` i JOIN `battlemon_moves` m ON m.`internal_name` = 'GYROBALL'
  SET i.`name` = CONCAT('TM74 ', m.`name`), i.`name_plural` = CONCAT('TM74 ', m.`name`),
    i.`description` = CONCAT('Teaches ', m.`name`, '. ', COALESCE(m.`description`, ''))
  WHERE i.`internal_name` = 'TM74';
UPDATE `battlemon_items` i JOIN `battlemon_moves` m ON m.`internal_name` = 'SWORDSDANCE'
  SET i.`name` = CONCAT('TM75 ', m.`name`), i.`name_plural` = CONCAT('TM75 ', m.`name`),
    i.`description` = CONCAT('Teaches ', m.`name`, '. ', COALESCE(m.`description`, ''))
  WHERE i.`internal_name` = 'TM75';
UPDATE `battlemon_items` i JOIN `battlemon_moves` m ON m.`internal_name` = 'STEALTHROCK'
  SET i.`name` = CONCAT('TM76 ', m.`name`), i.`name_plural` = CONCAT('TM76 ', m.`name`),
    i.`description` = CONCAT('Teaches ', m.`name`, '. ', COALESCE(m.`description`, ''))
  WHERE i.`internal_name` = 'TM76';
UPDATE `battlemon_items` i JOIN `battlemon_moves` m ON m.`internal_name` = 'PSYCHUP'
  SET i.`name` = CONCAT('TM77 ', m.`name`), i.`name_plural` = CONCAT('TM77 ', m.`name`),
    i.`description` = CONCAT('Teaches ', m.`name`, '. ', COALESCE(m.`description`, ''))
  WHERE i.`internal_name` = 'TM77';
UPDATE `battlemon_items` i JOIN `battlemon_moves` m ON m.`internal_name` = 'CAPTIVATE'
  SET i.`name` = CONCAT('TM78 ', m.`name`), i.`name_plural` = CONCAT('TM78 ', m.`name`),
    i.`description` = CONCAT('Teaches ', m.`name`, '. ', COALESCE(m.`description`, ''))
  WHERE i.`internal_name` = 'TM78';
UPDATE `battlemon_items` i JOIN `battlemon_moves` m ON m.`internal_name` = 'DARKPULSE'
  SET i.`name` = CONCAT('TM79 ', m.`name`), i.`name_plural` = CONCAT('TM79 ', m.`name`),
    i.`description` = CONCAT('Teaches ', m.`name`, '. ', COALESCE(m.`description`, ''))
  WHERE i.`internal_name` = 'TM79';
UPDATE `battlemon_items` i JOIN `battlemon_moves` m ON m.`internal_name` = 'ROCKSLIDE'
  SET i.`name` = CONCAT('TM80 ', m.`name`), i.`name_plural` = CONCAT('TM80 ', m.`name`),
    i.`description` = CONCAT('Teaches ', m.`name`, '. ', COALESCE(m.`description`, ''))
  WHERE i.`internal_name` = 'TM80';
UPDATE `battlemon_items` i JOIN `battlemon_moves` m ON m.`internal_name` = 'XSCISSOR'
  SET i.`name` = CONCAT('TM81 ', m.`name`), i.`name_plural` = CONCAT('TM81 ', m.`name`),
    i.`description` = CONCAT('Teaches ', m.`name`, '. ', COALESCE(m.`description`, ''))
  WHERE i.`internal_name` = 'TM81';
UPDATE `battlemon_items` i JOIN `battlemon_moves` m ON m.`internal_name` = 'SLEEPTALK'
  SET i.`name` = CONCAT('TM82 ', m.`name`), i.`name_plural` = CONCAT('TM82 ', m.`name`),
    i.`description` = CONCAT('Teaches ', m.`name`, '. ', COALESCE(m.`description`, ''))
  WHERE i.`internal_name` = 'TM82';
UPDATE `battlemon_items` i JOIN `battlemon_moves` m ON m.`internal_name` = 'NATURALGIFT'
  SET i.`name` = CONCAT('TM83 ', m.`name`), i.`name_plural` = CONCAT('TM83 ', m.`name`),
    i.`description` = CONCAT('Teaches ', m.`name`, '. ', COALESCE(m.`description`, ''))
  WHERE i.`internal_name` = 'TM83';
UPDATE `battlemon_items` i JOIN `battlemon_moves` m ON m.`internal_name` = 'POISONJAB'
  SET i.`name` = CONCAT('TM84 ', m.`name`), i.`name_plural` = CONCAT('TM84 ', m.`name`),
    i.`description` = CONCAT('Teaches ', m.`name`, '. ', COALESCE(m.`description`, ''))
  WHERE i.`internal_name` = 'TM84';
UPDATE `battlemon_items` i JOIN `battlemon_moves` m ON m.`internal_name` = 'DREAMEATER'
  SET i.`name` = CONCAT('TM85 ', m.`name`), i.`name_plural` = CONCAT('TM85 ', m.`name`),
    i.`description` = CONCAT('Teaches ', m.`name`, '. ', COALESCE(m.`description`, ''))
  WHERE i.`internal_name` = 'TM85';
UPDATE `battlemon_items` i JOIN `battlemon_moves` m ON m.`internal_name` = 'GRASSKNOT'
  SET i.`name` = CONCAT('TM86 ', m.`name`), i.`name_plural` = CONCAT('TM86 ', m.`name`),
    i.`description` = CONCAT('Teaches ', m.`name`, '. ', COALESCE(m.`description`, ''))
  WHERE i.`internal_name` = 'TM86';
UPDATE `battlemon_items` i JOIN `battlemon_moves` m ON m.`internal_name` = 'SWAGGER'
  SET i.`name` = CONCAT('TM87 ', m.`name`), i.`name_plural` = CONCAT('TM87 ', m.`name`),
    i.`description` = CONCAT('Teaches ', m.`name`, '. ', COALESCE(m.`description`, ''))
  WHERE i.`internal_name` = 'TM87';
UPDATE `battlemon_items` i JOIN `battlemon_moves` m ON m.`internal_name` = 'PLUCK'
  SET i.`name` = CONCAT('TM88 ', m.`name`), i.`name_plural` = CONCAT('TM88 ', m.`name`),
    i.`description` = CONCAT('Teaches ', m.`name`, '. ', COALESCE(m.`description`, ''))
  WHERE i.`internal_name` = 'TM88';
UPDATE `battlemon_items` i JOIN `battlemon_moves` m ON m.`internal_name` = 'UTURN'
  SET i.`name` = CONCAT('TM89 ', m.`name`), i.`name_plural` = CONCAT('TM89 ', m.`name`),
    i.`description` = CONCAT('Teaches ', m.`name`, '. ', COALESCE(m.`description`, ''))
  WHERE i.`internal_name` = 'TM89';
UPDATE `battlemon_items` i JOIN `battlemon_moves` m ON m.`internal_name` = 'SUBSTITUTE'
  SET i.`name` = CONCAT('TM90 ', m.`name`), i.`name_plural` = CONCAT('TM90 ', m.`name`),
    i.`description` = CONCAT('Teaches ', m.`name`, '. ', COALESCE(m.`description`, ''))
  WHERE i.`internal_name` = 'TM90';
UPDATE `battlemon_items` i JOIN `battlemon_moves` m ON m.`internal_name` = 'FLASHCANNON'
  SET i.`name` = CONCAT('TM91 ', m.`name`), i.`name_plural` = CONCAT('TM91 ', m.`name`),
    i.`description` = CONCAT('Teaches ', m.`name`, '. ', COALESCE(m.`description`, ''))
  WHERE i.`internal_name` = 'TM91';
UPDATE `battlemon_items` i JOIN `battlemon_moves` m ON m.`internal_name` = 'TRICKROOM'
  SET i.`name` = CONCAT('TM92 ', m.`name`), i.`name_plural` = CONCAT('TM92 ', m.`name`),
    i.`description` = CONCAT('Teaches ', m.`name`, '. ', COALESCE(m.`description`, ''))
  WHERE i.`internal_name` = 'TM92';
UPDATE `battlemon_items` i JOIN `battlemon_moves` m ON m.`internal_name` = 'WILDCHARGE'
  SET i.`name` = CONCAT('TM93 ', m.`name`), i.`name_plural` = CONCAT('TM93 ', m.`name`),
    i.`description` = CONCAT('Teaches ', m.`name`, '. ', COALESCE(m.`description`, ''))
  WHERE i.`internal_name` = 'TM93';
UPDATE `battlemon_items` i JOIN `battlemon_moves` m ON m.`internal_name` = 'SCALD'
  SET i.`name` = CONCAT('TM94 ', m.`name`), i.`name_plural` = CONCAT('TM94 ', m.`name`),
    i.`description` = CONCAT('Teaches ', m.`name`, '. ', COALESCE(m.`description`, ''))
  WHERE i.`internal_name` = 'TM94';
UPDATE `battlemon_items` i JOIN `battlemon_moves` m ON m.`internal_name` = 'SNARL'
  SET i.`name` = CONCAT('TM95 ', m.`name`), i.`name_plural` = CONCAT('TM95 ', m.`name`),
    i.`description` = CONCAT('Teaches ', m.`name`, '. ', COALESCE(m.`description`, ''))
  WHERE i.`internal_name` = 'TM95';
UPDATE `battlemon_items` i JOIN `battlemon_moves` m ON m.`internal_name` = 'VOLTSWITCH'
  SET i.`name` = CONCAT('TM96 ', m.`name`), i.`name_plural` = CONCAT('TM96 ', m.`name`),
    i.`description` = CONCAT('Teaches ', m.`name`, '. ', COALESCE(m.`description`, ''))
  WHERE i.`internal_name` = 'TM96';
UPDATE `battlemon_items` i JOIN `battlemon_moves` m ON m.`internal_name` = 'DAZZLINGGLEAM'
  SET i.`name` = CONCAT('TM97 ', m.`name`), i.`name_plural` = CONCAT('TM97 ', m.`name`),
    i.`description` = CONCAT('Teaches ', m.`name`, '. ', COALESCE(m.`description`, ''))
  WHERE i.`internal_name` = 'TM97';
UPDATE `battlemon_items` i JOIN `battlemon_moves` m ON m.`internal_name` = 'BULLDOZE'
  SET i.`name` = CONCAT('TM98 ', m.`name`), i.`name_plural` = CONCAT('TM98 ', m.`name`),
    i.`description` = CONCAT('Teaches ', m.`name`, '. ', COALESCE(m.`description`, ''))
  WHERE i.`internal_name` = 'TM98';
UPDATE `battlemon_items` i JOIN `battlemon_moves` m ON m.`internal_name` = 'LOWSWEEP'
  SET i.`name` = CONCAT('TM99 ', m.`name`), i.`name_plural` = CONCAT('TM99 ', m.`name`),
    i.`description` = CONCAT('Teaches ', m.`name`, '. ', COALESCE(m.`description`, ''))
  WHERE i.`internal_name` = 'TM99';
UPDATE `battlemon_items` i JOIN `battlemon_moves` m ON m.`internal_name` = 'NASTYPLOT'
  SET i.`name` = CONCAT('TM100 ', m.`name`), i.`name_plural` = CONCAT('TM100 ', m.`name`),
    i.`description` = CONCAT('Teaches ', m.`name`, '. ', COALESCE(m.`description`, ''))
  WHERE i.`internal_name` = 'TM100';
UPDATE `battlemon_items` i JOIN `battlemon_moves` m ON m.`internal_name` = 'CUT'
  SET i.`name` = CONCAT('HM01 ', m.`name`), i.`name_plural` = CONCAT('HM01 ', m.`name`),
    i.`description` = CONCAT('Teaches ', m.`name`, '. ', COALESCE(m.`description`, ''))
  WHERE i.`internal_name` = 'HM01';
UPDATE `battlemon_items` i JOIN `battlemon_moves` m ON m.`internal_name` = 'FLY'
  SET i.`name` = CONCAT('HM02 ', m.`name`), i.`name_plural` = CONCAT('HM02 ', m.`name`),
    i.`description` = CONCAT('Teaches ', m.`name`, '. ', COALESCE(m.`description`, ''))
  WHERE i.`internal_name` = 'HM02';
UPDATE `battlemon_items` i JOIN `battlemon_moves` m ON m.`internal_name` = 'SURF'
  SET i.`name` = CONCAT('HM03 ', m.`name`), i.`name_plural` = CONCAT('HM03 ', m.`name`),
    i.`description` = CONCAT('Teaches ', m.`name`, '. ', COALESCE(m.`description`, ''))
  WHERE i.`internal_name` = 'HM03';
UPDATE `battlemon_items` i JOIN `battlemon_moves` m ON m.`internal_name` = 'STRENGTH'
  SET i.`name` = CONCAT('HM04 ', m.`name`), i.`name_plural` = CONCAT('HM04 ', m.`name`),
    i.`description` = CONCAT('Teaches ', m.`name`, '. ', COALESCE(m.`description`, ''))
  WHERE i.`internal_name` = 'HM04';
UPDATE `battlemon_items` i JOIN `battlemon_moves` m ON m.`internal_name` = 'DEFOG'
  SET i.`name` = CONCAT('HM05 ', m.`name`), i.`name_plural` = CONCAT('HM05 ', m.`name`),
    i.`description` = CONCAT('Teaches ', m.`name`, '. ', COALESCE(m.`description`, ''))
  WHERE i.`internal_name` = 'HM05';
UPDATE `battlemon_items` i JOIN `battlemon_moves` m ON m.`internal_name` = 'ROCKSMASH'
  SET i.`name` = CONCAT('HM06 ', m.`name`), i.`name_plural` = CONCAT('HM06 ', m.`name`),
    i.`description` = CONCAT('Teaches ', m.`name`, '. ', COALESCE(m.`description`, ''))
  WHERE i.`internal_name` = 'HM06';

DELETE FROM `battlemon_shop` WHERE `item_internal_name` REGEXP '^(TM|HM)[0-9]+$';
INSERT INTO `battlemon_shop` (`item_internal_name`, `cost`, `sort_order`) VALUES
('TM01', 400, 1900),
('TM02', 400, 1901),
('TM03', 400, 1902),
('TM04', 400, 1903),
('TM05', 400, 1904),
('TM06', 400, 1905),
('TM07', 400, 1906),
('TM08', 400, 1907),
('TM09', 400, 1908),
('TM10', 400, 1909),
('TM11', 400, 1910),
('TM12', 400, 1911),
('TM13', 400, 1912),
('TM14', 400, 1913),
('TM15', 400, 1914),
('TM16', 400, 1915),
('TM17', 400, 1916),
('TM18', 400, 1917),
('TM19', 400, 1918),
('TM20', 400, 1919),
('TM21', 400, 1920),
('TM22', 400, 1921),
('TM23', 400, 1922),
('TM24', 400, 1923),
('TM25', 400, 1924),
('TM26', 400, 1925),
('TM27', 400, 1926),
('TM28', 400, 1927),
('TM29', 400, 1928),
('TM30', 400, 1929),
('TM31', 400, 1930),
('TM32', 400, 1931),
('TM33', 400, 1932),
('TM34', 400, 1933),
('TM35', 400, 1934),
('TM36', 400, 1935),
('TM37', 400, 1936),
('TM38', 400, 1937),
('TM39', 400, 1938),
('TM40', 400, 1939),
('TM41', 400, 1940),
('TM42', 400, 1941),
('TM43', 400, 1942),
('TM44', 400, 1943),
('TM45', 400, 1944),
('TM46', 400, 1945),
('TM47', 400, 1946),
('TM48', 400, 1947),
('TM49', 400, 1948),
('TM50', 400, 1949),
('TM51', 600, 1950),
('TM52', 600, 1951),
('TM53', 600, 1952),
('TM54', 600, 1953),
('TM55', 600, 1954),
('TM56', 600, 1955),
('TM57', 600, 1956),
('TM58', 600, 1957),
('TM59', 600, 1958),
('TM60', 600, 1959),
('TM61', 600, 1960),
('TM62', 600, 1961),
('TM63', 600, 1962),
('TM64', 600, 1963),
('TM65', 600, 1964),
('TM66', 600, 1965),
('TM67', 600, 1966),
('TM68', 600, 1967),
('TM69', 600, 1968),
('TM70', 600, 1969),
('TM71', 600, 1970),
('TM72', 600, 1971),
('TM73', 600, 1972),
('TM74', 600, 1973),
('TM75', 600, 1974),
('TM76', 600, 1975),
('TM77', 600, 1976),
('TM78', 600, 1977),
('TM79', 600, 1978),
('TM80', 600, 1979),
('TM81', 600, 1980),
('TM82', 600, 1981),
('TM83', 600, 1982),
('TM84', 600, 1983),
('TM85', 600, 1984),
('TM86', 600, 1985),
('TM87', 600, 1986),
('TM88', 600, 1987),
('TM89', 600, 1988),
('TM90', 600, 1989),
('TM91', 600, 1990),
('TM92', 600, 1991),
('TM93', 600, 1992),
('TM94', 600, 1993),
('TM95', 600, 1994),
('TM96', 600, 1995),
('TM97', 600, 1996),
('TM98', 600, 1997),
('TM99', 600, 1998),
('TM100', 600, 1999),
('HM01', 300, 2000),
('HM02', 300, 2001),
('HM03', 300, 2002),
('HM04', 300, 2003),
('HM05', 300, 2004),
('HM06', 300, 2005);
