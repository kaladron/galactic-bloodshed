// SPDX-License-Identifier: Apache-2.0

/// \file makeuniv.cc
/// \brief Universe creation command-line utility.

import std;
import dallib;
import gb.entities;
import gb.services;
import gb.creator;

namespace {

bool is_valid_token(std::string_view s) noexcept {
  return !s.empty() && !s.contains(' ');
}

void print_usage() {
  std::println(
      std::cout,
      "Usage: makeuniv [-a] [-b] [-d] [-e E] [-l MIN] [-m MAX] [-s N] "
      "[-p|--print-planets] [-w|--print-stars] [--deity-password <pass>] "
      "[--deity-gov-password <pass>] [-D|--database|--db <path>] [--flush] "
      "[-v|--version] [-h|--help]\n"
      "  -a                         Autoload star names.\n"
      "  -b                         Autoload planet names.\n"
      "  -d                         Use all defaults and autoloaded names "
      "(requires deity passwords).\n"
      "  -e E                       Make E% of stars have no planets.\n"
      "  -l MIN                     Other systems will have at least MIN "
      "planets.\n"
      "  -m MAX                     Other systems will have at most  MAX "
      "planets.\n"
      "  -s S                       The universe will have S stars.\n"
      "  -p, --print-planets        Print info and map of planets generated.\n"
      "  -w, --print-stars          Print info on stars generated.\n"
      "  --deity-password <pass>    Password for the Deity race.\n"
      "  --deity-gov-password <pass> Password for the Deity leader.\n"
      "  -D, --database, --db <path> Path to SQLite database (default: {})\n"
      "  --flush                    Delete any existing database before "
      "creating.\n"
      "  -v, --version              Display version information and exit.\n"
      "  -h, --help                 Display this help message and exit.\n",
      default_db_path().string());
}

bool parse_bounded_opt(std::string_view flag, int& i, int argc, char* argv[],
                       int min_val, int max_val, int& out) {
  if (i + 1 >= argc) {
    std::println(std::cerr, "Option \"{}\" requires an argument.", flag);
    return false;
  }
  const auto val = parse_int(argv[++i]);
  if (!val || *val < min_val || *val > max_val) {
    std::println(std::cerr,
                 "Invalid argument \"{}\" for \"{}\" (expected {}..{}).",
                 argv[i], flag, min_val, max_val);
    return false;
  }
  out = *val;
  return true;
}

void print_extra_database_files(
    std::ostream& out, std::string_view db_path,
    const std::vector<std::filesystem::path>& existing_files) {
  const bool show_files =
      existing_files.size() > 1 || existing_files.front() != db_path;
  if (!show_files) {
    return;
  }
  for (const auto& path : existing_files) {
    std::println(out, "  Found: {}", path.string());
  }
}

void print_existing_database_error(
    std::string_view db_path,
    const std::vector<std::filesystem::path>& existing_files) {
  std::println(std::cerr, "Error: Database \"{}\" already exists.", db_path);
  print_extra_database_files(std::cerr, db_path, existing_files);
  std::println(std::cerr,
               "Pass --flush to delete it and create a new universe.");
}

bool ensure_database_available(std::string_view db_path) {
  const auto check = GB::creator::inspect_database_path(db_path);
  if (check.status == GB::creator::DatabasePathStatus::Available) {
    return true;
  }
  if (check.status == GB::creator::DatabasePathStatus::Exists) {
    print_existing_database_error(db_path, check.existing_files);
    return false;
  }
  std::println(std::cerr, "Error: {}", check.error_message);
  return false;
}

enum class ExistingDbPolicy {
  Reject,
  PromptToFlush,
  Flush,
};

enum class DatabasePromptOutcome {
  Ready,
  FlushConfirmed,
  Abort,
};

DatabasePromptOutcome confirm_database_path(std::string_view db_path,
                                            ExistingDbPolicy policy) {
  const auto check = GB::creator::inspect_database_path(db_path);
  if (check.status == GB::creator::DatabasePathStatus::Available) {
    return DatabasePromptOutcome::Ready;
  }
  if (check.status != GB::creator::DatabasePathStatus::Exists) {
    std::println(std::cerr, "Error: {}", check.error_message);
    return DatabasePromptOutcome::Abort;
  }
  if (policy == ExistingDbPolicy::Flush) {
    return DatabasePromptOutcome::FlushConfirmed;
  }
  if (policy == ExistingDbPolicy::Reject) {
    print_existing_database_error(db_path, check.existing_files);
    return DatabasePromptOutcome::Abort;
  }

  std::println(std::cout, "\nDatabase \"{}\" already exists.", db_path);
  print_extra_database_files(std::cout, db_path, check.existing_files);
  std::print("Flush (delete) it and create a new universe? [y/n]> ");
  std::string line;
  if (!std::getline(std::cin, line)) {
    std::println(std::cerr, "\nAborted: database \"{}\" was not modified.",
                 db_path);
    return DatabasePromptOutcome::Abort;
  }
  if (line.empty() || (line[0] != 'y' && line[0] != 'Y')) {
    std::println(std::cout, "Database \"{}\" was not modified.", db_path);
    return DatabasePromptOutcome::Abort;
  }
  return DatabasePromptOutcome::FlushConfirmed;
}

}  // namespace

int main(int argc, char* argv[]) {
  std::string db_path = default_db_path().string();
  GB::creator::UniverseConfig config{};
  bool interactive = true;
  bool flush = false;

  bool star_names_set = false;
  bool planet_names_set = false;
  bool num_stars_set = false;
  bool min_planets_set = false;
  bool max_planets_set = false;

  for (int i = 1; i < argc; ++i) {
    std::string_view arg = argv[i];
    if (arg == "-h" || arg == "--help") {
      print_usage();
      return 0;
    }
    if (arg == "-v" || arg == "--version") {
      std::println(std::cout, "makeuniv {}", GB_VERSION);
      return 0;
    }
    if (arg == "--print-planets") {
      config.print_planet_info = true;
      continue;
    }
    if (arg == "--print-stars") {
      config.print_star_info = true;
      continue;
    }
    if (arg == "--flush") {
      flush = true;
      continue;
    }
    if (arg == "--deity-password") {
      if (i + 1 >= argc) {
        std::println(std::cerr, "Option \"{}\" requires an argument.", arg);
        return 1;
      }
      config.deity_password = argv[++i];
      continue;
    }
    if (arg.starts_with("--deity-password=")) {
      config.deity_password =
          arg.substr(std::string_view("--deity-password=").size());
      continue;
    }
    if (arg == "--deity-gov-password") {
      if (i + 1 >= argc) {
        std::println(std::cerr, "Option \"{}\" requires an argument.", arg);
        return 1;
      }
      config.deity_gov_password = argv[++i];
      continue;
    }
    if (arg.starts_with("--deity-gov-password=")) {
      config.deity_gov_password =
          arg.substr(std::string_view("--deity-gov-password=").size());
      continue;
    }
    if (arg == "--database" || arg == "--db" || arg == "-D") {
      if (i + 1 >= argc) {
        std::println(std::cerr, "Option \"{}\" requires an argument.", arg);
        return 1;
      }
      db_path = argv[++i];
    } else if (arg.starts_with("--database=")) {
      db_path = arg.substr(std::string_view("--database=").size());
    } else if (arg.starts_with("--db=")) {
      db_path = arg.substr(std::string_view("--db=").size());
    } else if (!arg.starts_with('-') || arg.size() != 2) {
      std::println(std::cerr, "Unknown option \"{}\".\n", arg);
      print_usage();
      return 1;
    } else {
      int parsed_val = 0;
      switch (arg[1]) {
        case 'a':
          config.auto_name_stars = true;
          star_names_set = true;
          break;
        case 'b':
          config.auto_name_planets = true;
          planet_names_set = true;
          break;
        case 'e':
          if (!parse_bounded_opt("-e", i, argc, argv, 0, 100,
                                 config.planetless_chance_percent)) {
            return 1;
          }
          break;
        case 'l':
          if (!parse_bounded_opt("-l", i, argc, argv, 1, 10,
                                 config.min_planets)) {
            return 1;
          }
          min_planets_set = true;
          break;
        case 'm':
          if (!parse_bounded_opt("-m", i, argc, argv, 1, 10,
                                 config.max_planets)) {
            return 1;
          }
          max_planets_set = true;
          break;
        case 's':
          if (!parse_bounded_opt("-s", i, argc, argv, 1, 255, parsed_val)) {
            return 1;
          }
          config.num_stars = static_cast<starnum_t>(parsed_val);
          num_stars_set = true;
          break;
        case 'p':
          config.print_planet_info = true;
          break;
        case 'w':
          config.print_star_info = true;
          break;
        case 'd':
          interactive = false;
          break;
        default:
          std::println(std::cerr, "Unknown option \"{}\".\n", arg);
          print_usage();
          return 1;
      }
    }
  }

  if (min_planets_set && max_planets_set &&
      config.min_planets > config.max_planets) {
    std::println(std::cerr,
                 "Error: Minimum planets ({}) cannot exceed maximum ({}).",
                 config.min_planets, config.max_planets);
    return 1;
  }

  if (!interactive) {
    config.auto_name_stars = true;
    config.auto_name_planets = true;
    config.print_planet_info = true;
    config.print_star_info = true;
    if (!num_stars_set) config.num_stars = 128;
    if (!min_planets_set) config.min_planets = std::min(1, config.max_planets);
    if (!max_planets_set) config.max_planets = std::max(10, config.min_planets);

    if (!is_valid_token(config.deity_password) ||
        !is_valid_token(config.deity_gov_password)) {
      std::println(std::cerr,
                   "Error: Non-interactive mode (-d) requires valid "
                   "--deity-password and "
                   "--deity-gov-password (non-empty and no spaces).");
      return 1;
    }
  }

  // Check for an existing database (and ask to flush in interactive mode)
  // before collecting prompts so users do not fill in options only to abort.
  // Deletion itself waits until all prompts succeed so canceling leaves the
  // prior database intact.
  const ExistingDbPolicy db_policy =
      flush ? ExistingDbPolicy::Flush
            : (interactive ? ExistingDbPolicy::PromptToFlush
                           : ExistingDbPolicy::Reject);
  const auto prompt_outcome = confirm_database_path(db_path, db_policy);
  if (prompt_outcome == DatabasePromptOutcome::Abort) {
    return 1;
  }
  if (prompt_outcome == DatabasePromptOutcome::FlushConfirmed) {
    flush = true;
  }

  if (interactive) {
    std::string line;
    if (!star_names_set) {
      std::print("\nDo you wish to use the file \"{}\" for star names? [y/n]> ",
                 config.star_names_file);
      if (!std::getline(std::cin, line)) return 1;
      config.auto_name_stars =
          (!line.empty() && (line[0] == 'y' || line[0] == 'Y'));
    }
    if (!planet_names_set) {
      std::print(
          "\nDo you wish to use the file \"{}\" for planet names? [y/n]> ",
          config.planet_names_file);
      if (!std::getline(std::cin, line)) return 1;
      config.auto_name_planets =
          (!line.empty() && (line[0] == 'y' || line[0] == 'Y'));
    }
    if (!num_stars_set) {
      while (true) {
        std::print("Number of stars [1-255]: ");
        if (!std::getline(std::cin, line)) return 1;
        auto val = parse_int(line);
        if (val.has_value() && *val >= 1 && *val <= 255) {
          config.num_stars = static_cast<starnum_t>(*val);
          break;
        }
      }
    }
    if (!min_planets_set) {
      while (true) {
        std::print("Minimum number of planets per system [1-10]: ");
        if (!std::getline(std::cin, line)) return 1;
        auto val = parse_int(line);
        if (val.has_value() && *val >= 1 && *val <= 10) {
          config.min_planets = *val;
          break;
        }
      }
    }
    if (!max_planets_set) {
      while (true) {
        std::print("Maximum number of planets per system [{}-10]: ",
                   config.min_planets);
        if (!std::getline(std::cin, line)) return 1;
        auto val = parse_int(line);
        if (val.has_value() && *val >= config.min_planets && *val <= 10) {
          config.max_planets = *val;
          break;
        }
      }
    }
    while (!is_valid_token(config.deity_password)) {
      std::print("Enter the password for the Deity race: ");
      if (!std::getline(std::cin, config.deity_password)) return 1;
    }
    while (!is_valid_token(config.deity_gov_password)) {
      std::print("Enter the password for the Deity leader: ");
      if (!std::getline(std::cin, config.deity_gov_password)) return 1;
    }
  }

  if (flush) {
    const auto removed = GB::creator::remove_database_files(db_path);
    if (!removed) {
      std::println(std::cerr, "Error: {}", removed.error());
      return 1;
    }
  } else if (interactive && !ensure_database_available(db_path)) {
    // Re-check in case database files appeared while awaiting interactive
    // input.
    return 1;
  }

  Database db(db_path);
  GB::creator::UniverseGenerator generator(config);
  auto result = generator.generate(db);

  std::println(std::cout,
               "\nUniverse successfully generated in \"{}\":", db_path);
  std::println(std::cout, "  Stars created: {}", result.num_stars);
  std::println(std::cout, "  Planets created (non-asteroid): {}",
               result.planet_count);
  std::println(std::cout, "  Total resources seeded: {}",
               result.total_resources);

  return 0;
}
