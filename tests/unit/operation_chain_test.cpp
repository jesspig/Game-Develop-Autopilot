#include "composition/operation_chain.hpp"

#include <gtest/gtest.h>

#include <string>

using game_develop_autopilot::composition::OperationChain;

TEST(OperationChainTest, StepsOneThroughThirtyTwoBuildCompleteChain) {
  OperationChain chain;
  EXPECT_TRUE(chain.empty());
  for (int step = 1; step <= 32; ++step) {
    const std::string name = "step" + std::to_string(step);
    ASSERT_TRUE(chain.append(name)) << step;
    EXPECT_FALSE(chain.empty());
    EXPECT_EQ(chain.size(), static_cast<std::size_t>(step));
    EXPECT_EQ(chain.entries().size(), chain.size());
    EXPECT_EQ(chain.entries().back(), name);
  }
  EXPECT_EQ(chain.entries().front(), "step1");
  EXPECT_EQ(chain.entries().back(), "step32");
}

TEST(OperationChainTest, StepThirtyThreeAndLaterStayPresentAndCapped) {
  OperationChain chain;
  for (int step = 1; step <= 40; ++step)
    chain.append("step" + std::to_string(step));
  EXPECT_FALSE(chain.empty());
  EXPECT_EQ(chain.size(), OperationChain::kLimit);
  EXPECT_EQ(chain.size(), 32u);
  EXPECT_EQ(chain.entries().front(), "step1");
  EXPECT_EQ(chain.entries().back(), "step32");
  for (int step = 33; step <= 40; ++step) {
    EXPECT_FALSE(chain.append("later" + std::to_string(step)));
    EXPECT_FALSE(chain.empty());
    EXPECT_EQ(chain.size(), 32u);
  }
}
