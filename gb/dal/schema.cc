// SPDX-License-Identifier: Apache-2.0

/// \file schema.cc
/// \brief SQLite schema initialization for all persistent game tables.

module;

import std;

module dallib;

void initialize_schema(Database& db) {
  const char* tbl_create = R"(
  CREATE TABLE tbl_star(
    id INT PRIMARY KEY NOT NULL CHECK (id >= 1),
    data TEXT NOT NULL CHECK (json_valid(data) AND json_type(data) = 'object')) STRICT;

  CREATE TABLE tbl_race(
    id INT PRIMARY KEY NOT NULL CHECK (id >= 1),
    data TEXT NOT NULL CHECK (json_valid(data) AND json_type(data) = 'object'),
    gov_ship INT GENERATED ALWAYS AS (json_extract(data, '$.Gov_ship')) STORED,
    FOREIGN KEY(gov_ship) REFERENCES tbl_ship(id)) STRICT;

  CREATE TABLE tbl_planet(
    star_id INT NOT NULL CHECK (star_id >= 1),
    planet_order INT NOT NULL CHECK (planet_order >= 1),
    data TEXT NOT NULL CHECK (json_valid(data) AND json_type(data) = 'object'),
    slaved_to INT GENERATED ALWAYS AS (json_extract(data, '$.slaved_to')) STORED,
    PRIMARY KEY(star_id, planet_order),
    FOREIGN KEY(star_id) REFERENCES tbl_star(id),
    FOREIGN KEY(slaved_to) REFERENCES tbl_race(id)) STRICT;

  CREATE TABLE tbl_sector(
    star_id INT NOT NULL CHECK (star_id >= 1),
    planet_order INT NOT NULL CHECK (planet_order >= 1),
    xpos INT NOT NULL CHECK (xpos >= 0),
    ypos INT NOT NULL CHECK (ypos >= 0),
    eff INT NOT NULL CHECK (eff BETWEEN 0 AND 100),
    fert INT NOT NULL CHECK (fert BETWEEN 0 AND 100),
    mobilization INT NOT NULL CHECK (mobilization BETWEEN 0 AND 100),
    crystals INT NOT NULL CHECK (crystals >= 0),
    resource INT NOT NULL CHECK (resource >= 0),
    popn INT NOT NULL CHECK (popn >= 0),
    troops INT NOT NULL CHECK (troops >= 0),
    owner INT,
    -- 0..8 = SectorType::SEC_SEA..SEC_WASTED (pinned in sector_repository.cc).
    type INT NOT NULL CHECK (type BETWEEN 0 AND 8),
    condition INT NOT NULL CHECK (condition BETWEEN 0 AND 8),
    PRIMARY KEY(star_id, planet_order, xpos, ypos),
    FOREIGN KEY(star_id, planet_order) REFERENCES tbl_planet(star_id, planet_order),
    FOREIGN KEY(owner) REFERENCES tbl_race(id)) WITHOUT ROWID, STRICT;

  CREATE TABLE tbl_power(
    id INT PRIMARY KEY NOT NULL CHECK (id >= 1),
    data TEXT NOT NULL CHECK (json_valid(data) AND json_type(data) = 'object'),
    FOREIGN KEY(id) REFERENCES tbl_race(id)) STRICT;

  CREATE TABLE tbl_universe(
    id INT PRIMARY KEY NOT NULL DEFAULT 1 CHECK (id = 1),
    data TEXT NOT NULL CHECK (json_valid(data) AND json_type(data) = 'object')) STRICT;

  CREATE TABLE tbl_server_state(
    id INT PRIMARY KEY NOT NULL DEFAULT 1 CHECK (id = 1),
    data TEXT NOT NULL CHECK (json_valid(data) AND json_type(data) = 'object')) STRICT;

  CREATE TABLE tbl_block(
    id INT PRIMARY KEY NOT NULL CHECK (id >= 1),
    data TEXT NOT NULL CHECK (json_valid(data) AND json_type(data) = 'object'),
    FOREIGN KEY(id) REFERENCES tbl_race(id)) STRICT;

  CREATE TABLE tbl_commod(
    id INTEGER PRIMARY KEY AUTOINCREMENT CHECK (id >= 1),
    owner INT NOT NULL CHECK (owner >= 1),
    governor INT NOT NULL CHECK (governor >= 1),
    -- 0..3 = CommodType::RESOURCE..CRYSTAL (pinned in domain_types.cppm).
    type INT NOT NULL CHECK (type BETWEEN 0 AND 3),
    amount INT NOT NULL CHECK (amount >= 1),
    deliver INT NOT NULL CHECK (deliver IN (0, 1)),
    star_from INT NOT NULL CHECK (star_from >= 1),
    planet_from INT NOT NULL CHECK (planet_from >= 1),
    bidder INT CHECK (bidder IS NULL OR bidder >= 1),
    bid_governor INT CHECK (bid_governor IS NULL OR bid_governor >= 1),
    bid_amount INT CHECK (bid_amount IS NULL OR bid_amount >= 1),
    star_to INT CHECK (star_to IS NULL OR star_to >= 1),
    planet_to INT CHECK (planet_to IS NULL OR planet_to >= 1),
    CHECK (
      (bidder IS NULL AND bid_governor IS NULL AND bid_amount IS NULL AND
       star_to IS NULL AND planet_to IS NULL) OR
      (bidder IS NOT NULL AND bid_governor IS NOT NULL AND
       bid_amount IS NOT NULL AND star_to IS NOT NULL AND
       planet_to IS NOT NULL)
    ),
    FOREIGN KEY(owner) REFERENCES tbl_race(id),
    FOREIGN KEY(bidder) REFERENCES tbl_race(id),
    FOREIGN KEY(star_from, planet_from) REFERENCES tbl_planet(star_id, planet_order),
    FOREIGN KEY(star_to, planet_to) REFERENCES tbl_planet(star_id, planet_order)) STRICT;

  CREATE TABLE tbl_ship(
    id INTEGER PRIMARY KEY AUTOINCREMENT CHECK (id >= 1),
    data TEXT NOT NULL CHECK (json_valid(data) AND json_type(data) = 'object'),
    owner INT GENERATED ALWAYS AS (json_extract(data, '$.owner')) STORED,
    -- 0..45 = ShipType::STYPE_POD..STYPE_LANDER (pinned in ship_types.cppm and
    -- ship_repository.cc).
    type INT NOT NULL GENERATED ALWAYS AS (json_extract(data, '$.type')) STORED CHECK (type BETWEEN 0 AND 45),
    location_kind TEXT NOT NULL GENERATED ALWAYS AS (json_extract(data, '$.location.kind')) STORED,
    frame_kind TEXT GENERATED ALWAYS AS (json_extract(data, '$.location.frame.kind')) STORED,
    orbit_star INT GENERATED ALWAYS AS (
      COALESCE(
        json_extract(data, '$.location.frame.star'),
        json_extract(data, '$.location.frame.planet.star'),
        json_extract(data, '$.location.planet.star')
      )
    ) STORED,
    orbit_planet INT GENERATED ALWAYS AS (
      COALESCE(
        json_extract(data, '$.location.frame.planet.planet'),
        json_extract(data, '$.location.planet.planet')
      )
    ) STORED,
    carrier_id INT GENERATED ALWAYS AS (json_extract(data, '$.location.carrier')) STORED,
    moored_partner_id INT GENERATED ALWAYS AS (json_extract(data, '$.location.partner')) STORED,
    order_kind TEXT GENERATED ALWAYS AS (json_extract(data, '$.location.order.kind')) STORED,
    dest_star INT GENERATED ALWAYS AS (
      COALESCE(
        json_extract(data, '$.location.order.star'),
        json_extract(data, '$.location.order.planet.star')
      )
    ) STORED,
    dest_planet INT GENERATED ALWAYS AS (json_extract(data, '$.location.order.planet.planet')) STORED,
    dest_ship INT GENERATED ALWAYS AS (json_extract(data, '$.location.order.ship')) STORED,
    protect_ship INT GENERATED ALWAYS AS (json_extract(data, '$.protect.ship')) STORED,
    aimed_shipno INT GENERATED ALWAYS AS (json_extract(data, '$.special.shipno')) STORED,
    aimed_snum INT GENERATED ALWAYS AS (json_extract(data, '$.special.snum')) STORED,
    aimed_pnum INT GENERATED ALWAYS AS (json_extract(data, '$.special.pnum')) STORED,
    mind_target_player INT GENERATED ALWAYS AS (json_extract(data, '$.special.target_player')) STORED,
    mind_who_killed INT GENERATED ALWAYS AS (json_extract(data, '$.special.who_killed')) STORED,
    transport_target_ship INT GENERATED ALWAYS AS (json_extract(data, '$.special.target_ship')) STORED,
    CHECK (
      (location_kind IN ('spaceborne', 'moored') AND frame_kind IS NOT NULL AND (
        (frame_kind = 'deep_space' AND orbit_star IS NULL AND orbit_planet IS NULL) OR
        (frame_kind = 'in_star' AND orbit_star IS NOT NULL AND orbit_planet IS NULL) OR
        (frame_kind = 'orbiting_planet' AND orbit_star IS NOT NULL AND orbit_planet IS NOT NULL)
      ) AND carrier_id IS NULL AND (
        (location_kind = 'spaceborne' AND moored_partner_id IS NULL) OR
        (location_kind = 'moored' AND moored_partner_id IS NOT NULL)
      )) OR
      (location_kind = 'landed' AND frame_kind IS NULL AND
       orbit_star IS NOT NULL AND orbit_planet IS NOT NULL AND
       carrier_id IS NULL AND moored_partner_id IS NULL) OR
      (location_kind = 'berthed' AND frame_kind IS NULL AND
       orbit_star IS NULL AND orbit_planet IS NULL AND
       carrier_id IS NOT NULL AND moored_partner_id IS NULL)
    ),
    CHECK (
      (location_kind != 'spaceborne' AND order_kind IS NULL AND
       dest_star IS NULL AND dest_planet IS NULL AND dest_ship IS NULL) OR
      (location_kind = 'spaceborne' AND order_kind IS NOT NULL AND (
        (order_kind IN ('none', 'course') AND dest_star IS NULL AND dest_planet IS NULL AND dest_ship IS NULL) OR
        (order_kind = 'star' AND dest_star IS NOT NULL AND dest_planet IS NULL AND dest_ship IS NULL) OR
        (order_kind = 'planet' AND dest_star IS NOT NULL AND dest_planet IS NOT NULL AND dest_ship IS NULL) OR
        (order_kind = 'ship' AND dest_star IS NULL AND dest_planet IS NULL AND dest_ship IS NOT NULL)
      ))
    ),
    -- 23 = OTYPE_VN, 24 = OTYPE_BERS (pinned in gb/entities/ship/ship_types.cppm).
    CHECK (owner IS NOT NULL OR type IN (23, 24)),
    -- SQLite FKs default to MATCH SIMPLE, so reject orphan aimed_pnum without
    -- aimed_snum.
    CHECK (aimed_pnum IS NULL OR aimed_snum IS NOT NULL),
    FOREIGN KEY(owner) REFERENCES tbl_race(id),
    FOREIGN KEY(orbit_star) REFERENCES tbl_star(id),
    FOREIGN KEY(orbit_star, orbit_planet) REFERENCES tbl_planet(star_id, planet_order),
    FOREIGN KEY(carrier_id) REFERENCES tbl_ship(id),
    FOREIGN KEY(moored_partner_id) REFERENCES tbl_ship(id),
    FOREIGN KEY(dest_star) REFERENCES tbl_star(id),
    FOREIGN KEY(dest_star, dest_planet) REFERENCES tbl_planet(star_id, planet_order),
    FOREIGN KEY(dest_ship) REFERENCES tbl_ship(id),
    FOREIGN KEY(protect_ship) REFERENCES tbl_ship(id),
    FOREIGN KEY(aimed_shipno) REFERENCES tbl_ship(id),
    FOREIGN KEY(aimed_snum) REFERENCES tbl_star(id),
    FOREIGN KEY(aimed_snum, aimed_pnum) REFERENCES tbl_planet(star_id, planet_order),
    FOREIGN KEY(mind_target_player) REFERENCES tbl_race(id),
    FOREIGN KEY(mind_who_killed) REFERENCES tbl_race(id),
    FOREIGN KEY(transport_target_ship) REFERENCES tbl_ship(id)) STRICT;

  CREATE INDEX idx_ship_owner ON tbl_ship(owner);
  CREATE INDEX idx_ship_orbit ON tbl_ship(orbit_star, orbit_planet, location_kind, frame_kind);
  CREATE INDEX idx_ship_carrier ON tbl_ship(carrier_id);
  CREATE INDEX idx_ship_moored_partner ON tbl_ship(moored_partner_id);
  CREATE INDEX idx_ship_dest_ship ON tbl_ship(dest_ship);

  CREATE TABLE tbl_ship_exam(
    -- 0..45 = ShipType::STYPE_POD..STYPE_LANDER (pinned in ship_types.cppm and
    -- ship_repository.cc).
    id INT PRIMARY KEY NOT NULL CHECK (id BETWEEN 0 AND 45),
    data TEXT NOT NULL CHECK (json_valid(data) AND json_type(data) = 'object')) STRICT;

  CREATE TABLE tbl_news(
    id INTEGER PRIMARY KEY AUTOINCREMENT CHECK (id >= 1),
    -- 0..3 = NewsType::ANNOUNCE..TRANSFER (pinned in domain_types.cppm).
    type INT NOT NULL CHECK (type BETWEEN 0 AND 3),
    message TEXT NOT NULL,
    timestamp INT NOT NULL) STRICT;

  -- SQLite appends the implicit rowid `id`, so idx_news_type acts as (type, id)
  -- for get_since(type, since_id) while idx_news_timestamp covers timestamp
  -- ordering for full-category reads.
  CREATE INDEX idx_news_type ON tbl_news(type);
  CREATE INDEX idx_news_timestamp ON tbl_news(type, timestamp);

  CREATE TABLE tbl_telegram(
    id INTEGER PRIMARY KEY AUTOINCREMENT CHECK (id >= 1),
    recipient_player INT NOT NULL CHECK (recipient_player >= 1),
    recipient_governor INT NOT NULL CHECK (recipient_governor >= 1),
    message TEXT NOT NULL,
    timestamp INT NOT NULL,
    FOREIGN KEY(recipient_player) REFERENCES tbl_race(id)) STRICT;

  CREATE INDEX idx_telegram_recipient ON tbl_telegram(recipient_player, recipient_governor);
)";

  db.execute_sql(tbl_create, "Failed to initialize database schema");
}
