// SPDX-License-Identifier: Apache-2.0

/// \file telegram_test.cc
/// \brief Comprehensive unit tests for Telegram system (post, existence,
/// retrieve, timestamps, selective deletion, broadcast, purge, FIFO order).

import dallib;
import gb.entities;
import gb.repositories;
import gb.services;
import test;
import std;

int main() {
  TestContext ctx;
  ctx.with_races();
  Database& db = ctx.db;
  EntityManager& em = ctx.em;
  {
    JsonStore store(db);
    RaceRepository races(store);
    for (player_t p = 5; p <= 10; ++p) {
      races.save(
          make_test_race({.player = p, .name = std::format("Race{}", p)}));
    }
  }

  std::println(std::cout, "Running telegram system tests...\n");

  // Post telegram using EntityManager
  std::println(std::cout, "Post telegram");
  em.post_telegram(10, 1, "First telegram to player 10, governor 1\n");
  em.post_telegram(10, 1, "Second telegram to player 10, governor 1\n");
  em.post_telegram(10, 2, "Telegram to player 10, governor 2\n");
  em.post_telegram(2, 1, "Telegram to player 2, governor 1\n");
  std::println(std::cout, "  ✓ Posted 4 telegrams");

  // Check if telegrams exist
  std::println(std::cout, "\nTest 2: Check telegram existence");
  test::expect_true(em.has_telegrams(10, 1));
  test::expect_true(em.has_telegrams(10, 2));
  test::expect_true(em.has_telegrams(2, 1));
  test::expect_false(em.has_telegrams(3, 1));   // No telegrams for player 3
  test::expect_false(em.has_telegrams(10, 3));  // No telegrams for governor 3
  std::println(std::cout, "  ✓ has_telegrams() works correctly");

  // Retrieve telegrams
  std::println(std::cout, "\nTest 3: Retrieve telegrams");
  auto telegrams_p10g1 = em.get_telegrams(10, 1);
  test::expect_eq(telegrams_p10g1.size(), 2);
  test::expect_eq(telegrams_p10g1[0].message,
                  "First telegram to player 10, governor 1\n");
  test::expect_eq(telegrams_p10g1[1].message,
                  "Second telegram to player 10, governor 1\n");
  test::expect_eq(telegrams_p10g1[0].recipient_player, 10);
  test::expect_eq(telegrams_p10g1[0].recipient_governor, 1);
  std::println(std::cout,
               "  ✓ Retrieved 2 telegrams for player 10, governor 1");

  auto telegrams_p10g2 = em.get_telegrams(10, 2);
  test::expect_eq(telegrams_p10g2.size(), 1);
  test::expect_eq(telegrams_p10g2[0].message,
                  "Telegram to player 10, governor 2\n");
  std::println(std::cout, "  ✓ Retrieved 1 telegram for player 10, governor 2");

  auto telegrams_p2g1 = em.get_telegrams(2, 1);
  test::expect_eq(telegrams_p2g1.size(), 1);
  test::expect_eq(telegrams_p2g1[0].message,
                  "Telegram to player 2, governor 1\n");
  std::println(std::cout, "  ✓ Retrieved 1 telegram for player 2, governor 1");

  // Verify timestamps are set
  std::println(std::cout, "\nTest 4: Verify timestamps");
  for (const auto& telegram : telegrams_p10g1) {
    test::expect_gt(telegram.timestamp, 0);
    std::println(std::cout, "  ✓ Telegram ID {} has timestamp {}", telegram.id,
                 telegram.timestamp);
  }

  // Delete telegrams for specific governor
  std::println(std::cout, "\nTest 5: Delete telegrams for governor");
  em.delete_telegrams(10, 1);
  test::expect_false(em.has_telegrams(10, 1));
  test::expect_true(
      em.has_telegrams(10, 2));  // Other governor still has telegrams
  test::expect_true(
      em.has_telegrams(2, 1));  // Other player still has telegrams
  std::println(std::cout, "  ✓ Deleted telegrams for player 10, governor 1");

  // Verify deletion
  std::println(std::cout, "\nTest 6: Verify deletion");
  auto after_delete = em.get_telegrams(10, 1);
  test::expect_true(after_delete.empty());
  std::println(std::cout, "  ✓ No telegrams remain after deletion");

  // Test push_telegram() function (high-level API)
  std::println(std::cout, "\nTest 7: Test push_telegram() function");
  push_telegram(em, 3, 1, "Message via push_telegram\n");
  test::expect_true(em.has_telegrams(3, 1));
  auto telegrams_p3g1 = em.get_telegrams(3, 1);
  test::expect_eq(telegrams_p3g1.size(), 1);
  test::expect_eq(telegrams_p3g1[0].message, "Message via push_telegram\n");
  std::println(std::cout, "  ✓ push_telegram() works correctly");

  // Test push_telegram_race() function (sends to all active governors)
  std::println(std::cout, "\nTest 8: Test push_telegram_race() function");

  // Create a race with multiple active governors
  JsonStore store(db);
  RaceRepository race_repo(store);

  Race race4 = make_test_race({.player = 4, .name = "Test Race"});
  race4.appoint_governor(2);
  race4.appoint_governor(3);
  race_repo.save(race4);

  push_telegram_race(em, 4, "Broadcast to all governors\n");
  test::expect_true(em.has_telegrams(4, 1));
  test::expect_true(em.has_telegrams(4, 2));
  test::expect_true(em.has_telegrams(4, 3));
  auto p4g1 = em.get_telegrams(4, 1);
  auto p4g2 = em.get_telegrams(4, 2);
  auto p4g3 = em.get_telegrams(4, 3);
  test::expect_eq(p4g1.size(), 1);
  test::expect_eq(p4g2.size(), 1);
  test::expect_eq(p4g3.size(), 1);
  test::expect_eq(p4g1[0].message, "Broadcast to all governors\n");
  test::expect_eq(p4g2[0].message, "Broadcast to all governors\n");
  test::expect_eq(p4g3[0].message, "Broadcast to all governors\n");
  std::println(std::cout,
               "  ✓ push_telegram_race() broadcasts to all active governors");

  // Purge all telegrams
  std::println(std::cout, "\nTest 9: Purge all telegrams");
  em.purge_all_telegrams();
  test::expect_false(em.has_telegrams(10, 2));
  test::expect_false(em.has_telegrams(2, 1));
  test::expect_false(em.has_telegrams(3, 1));
  test::expect_false(em.has_telegrams(4, 1));
  test::expect_false(em.has_telegrams(4, 2));
  test::expect_false(em.has_telegrams(4, 3));
  std::println(std::cout, "  ✓ All telegrams purged successfully");

  // Test with special characters and long messages
  std::println(std::cout,
               "\nTest 10: Test special characters and long messages");
  std::string special_msg = "Special chars: <>|&;$`\"'\\n\ttest\n";
  em.post_telegram(5, 1, special_msg);
  auto special_telegrams = em.get_telegrams(5, 1);
  test::expect_eq(special_telegrams.size(), 1);
  test::expect_eq(special_telegrams[0].message, special_msg);
  std::println(std::cout, "  ✓ Special characters handled correctly");

  std::string long_msg(1000, 'X');
  long_msg += "\n";
  em.post_telegram(5, 2, long_msg);
  auto long_telegrams = em.get_telegrams(5, 2);
  test::expect_eq(long_telegrams.size(), 1);
  test::expect_eq(long_telegrams[0].message, long_msg);
  std::println(std::cout, "  ✓ Long messages (1000+ chars) handled correctly");

  // Test empty message handling
  std::println(std::cout, "\nTest 11: Test empty message");
  em.post_telegram(6, 1, "");
  auto empty_telegrams = em.get_telegrams(6, 1);
  test::expect_eq(empty_telegrams.size(), 1);
  test::expect_eq(empty_telegrams[0].message, "");
  std::println(std::cout, "  ✓ Empty messages handled correctly");

  // Test order preservation (FIFO)
  std::println(std::cout, "\nTest 12: Test FIFO order preservation");
  em.post_telegram(7, 1, "First\n");
  em.post_telegram(7, 1, "Second\n");
  em.post_telegram(7, 1, "Third\n");
  auto ordered_telegrams = em.get_telegrams(7, 1);
  test::expect_eq(ordered_telegrams.size(), 3);
  test::expect_eq(ordered_telegrams[0].message, "First\n");
  test::expect_eq(ordered_telegrams[1].message, "Second\n");
  test::expect_eq(ordered_telegrams[2].message, "Third\n");
  // Timestamps should be in order (may be equal if added very quickly)
  test::expect_le(ordered_telegrams[0].timestamp,
                  ordered_telegrams[1].timestamp);
  test::expect_le(ordered_telegrams[1].timestamp,
                  ordered_telegrams[2].timestamp);
  std::println(std::cout, "  ✓ Telegrams retrieved in FIFO order");

  // Test multiple recipients don't interfere
  std::println(std::cout, "\nTest 13: Test recipient isolation");
  em.post_telegram(8, 1, "Player 8, Gov 1\n");
  em.post_telegram(8, 2, "Player 8, Gov 2\n");
  em.post_telegram(9, 1, "Player 9, Gov 1\n");

  auto p8g1_telegrams = em.get_telegrams(8, 1);
  auto p8g2_telegrams = em.get_telegrams(8, 2);
  auto p9g1_telegrams = em.get_telegrams(9, 1);

  test::expect_eq(p8g1_telegrams.size(), 1);
  test::expect_eq(p8g2_telegrams.size(), 1);
  test::expect_eq(p9g1_telegrams.size(), 1);
  test::expect_eq(p8g1_telegrams[0].message, "Player 8, Gov 1\n");
  test::expect_eq(p8g2_telegrams[0].message, "Player 8, Gov 2\n");
  test::expect_eq(p9g1_telegrams[0].message, "Player 9, Gov 1\n");
  std::println(std::cout, "  ✓ Recipient isolation works correctly");

  // Delete one recipient's telegrams doesn't affect others
  std::println(std::cout, "\nTest 14: Test selective deletion");
  em.delete_telegrams(8, 1);
  test::expect_false(em.has_telegrams(8, 1));
  test::expect_true(
      em.has_telegrams(8, 2));  // Different governor still has telegrams
  test::expect_true(
      em.has_telegrams(9, 1));  // Different player still has telegrams
  std::println(std::cout,
               "  ✓ Selective deletion doesn't affect other recipients");

  std::println(std::cout, "\n✅ All telegram system tests passed!");
  return 0;
}
