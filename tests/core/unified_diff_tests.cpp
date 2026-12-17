#include <catch_amalgamated.hpp>

#include <ac_srv/core/unified_diff.hpp>

#include <string>

using ac_srv::core::unified_diff;

namespace
{
    constexpr auto kCommittedCfg = "[SERVER]\nNAME=Old\nCARS=a\nTRACK=monza\nA=1\nB=2\nC=3\nD=4\nE=5\nF=6\nG=7\nH=8\nMAX_CLIENTS=10\n";
    constexpr auto kDraftCfg = "[SERVER]\nNAME=New\nCARS=a\nTRACK=monza\nA=1\nB=2\nC=3\nD=4\nE=5\nF=6\nG=7\nH=8\nMAX_CLIENTS=12\nNEW_KEY=1\n";
}

// Expected outputs below were produced by `git diff --no-index -U3` on the same inputs
// (minus git's own "diff --git"/"index" lines and its function-context suffix after "@@").

TEST_CASE("Unified diff renders separate hunks with three lines of context", "[diff]")
{
    CHECK(unified_diff(kCommittedCfg, kDraftCfg, "a/server_cfg.ini", "b/server_cfg.ini") ==
          "--- a/server_cfg.ini\n"
          "+++ b/server_cfg.ini\n"
          "@@ -1,5 +1,5 @@\n"
          " [SERVER]\n"
          "-NAME=Old\n"
          "+NAME=New\n"
          " CARS=a\n"
          " TRACK=monza\n"
          " A=1\n"
          "@@ -10,4 +10,5 @@\n"
          " F=6\n"
          " G=7\n"
          " H=8\n"
          "-MAX_CLIENTS=10\n"
          "+MAX_CLIENTS=12\n"
          "+NEW_KEY=1\n");
}

TEST_CASE("Unified diff is empty when only line endings differ", "[diff]")
{
    CHECK(unified_diff(kCommittedCfg, kCommittedCfg, "a", "b").empty());
    CHECK(unified_diff("[SERVER]\r\nNAME=x\r\n", "[SERVER]\nNAME=x", "a", "b").empty());
}

TEST_CASE("Unified diff of a file that was created or emptied", "[diff]")
{
    CHECK(unified_diff("", "x\n", "a/f", "b/f") == "--- a/f\n+++ b/f\n@@ -0,0 +1 @@\n+x\n");
    CHECK(unified_diff("x\n", "", "a/f", "b/f") == "--- a/f\n+++ b/f\n@@ -1 +0,0 @@\n-x\n");
}

TEST_CASE("Unified diff joins changes separated by up to six unchanged lines into one hunk", "[diff]")
{
    // git diff --no-index -U3: lines 2 and 9 changed, six unchanged lines between them.
    CHECK(unified_diff("1\n2\n3\n4\n5\n6\n7\n8\n9\n10\n", "1\nB\n3\n4\n5\n6\n7\n8\nI\n10\n", "a", "b") ==
          "--- a\n+++ b\n"
          "@@ -1,10 +1,10 @@\n"
          " 1\n-2\n+B\n 3\n 4\n 5\n 6\n 7\n 8\n-9\n+I\n 10\n");
}
