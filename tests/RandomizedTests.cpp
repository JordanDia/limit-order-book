#include <gtest/gtest.h>
#include "orderbook/OrderBook.hpp"
#include "ReferenceBook.hpp"

#include <random>


void CompareBooks(const OrderBook& o, const ReferenceBook& r, Price low, Price high)
{
    EXPECT_EQ(o.BestBid(), r.BestBid());
    EXPECT_EQ(o.BestAsk(), r.BestAsk());

    for (Price i = low; i <= high; i++)
    {
        EXPECT_EQ(o.VolumeAt(Side::Buy, i), r.VolumeAt(Side::Buy, i)) << "Buy volume at price " << i;
        EXPECT_EQ(o.VolumeAt(Side::Sell, i), r.VolumeAt(Side::Sell, i)) << "Sell volume at price " << i;
    }
}

TEST(Randomized, MatchesReferenceBook)
{
    for (std::size_t seed = 1; seed <= 20; seed++)
    {
        SCOPED_TRACE("Seed Number: " + std::to_string(seed));

        OrderBook orderBook(5000, 30000, 1'000'000);
        ReferenceBook referenceBook;

        std::mt19937 gen(seed);

        std::uniform_int_distribution<int> actionDist(0, 99);
        std::uniform_int_distribution<int> priceDist(0, 5);
        std::uniform_int_distribution<int> quantityDist(1, 100);
        std::bernoulli_distribution invalidQty;
        std::bernoulli_distribution sideDist;
        std::bernoulli_distribution pickValidIdDist(0.7);

        std::vector<OrderId> orderIds;

        for (int i = 0; i < 4000; i++)
        {
            int actionNumber = actionDist(gen);
            SCOPED_TRACE("Step Number " + std::to_string(i));

            if (actionNumber < 60) // limit order
            {
                Price price = 10000 + priceDist(gen);
                Quantity quantity = quantityDist(gen);
                Side side = static_cast<Side>(sideDist(gen));

                AddResult r1 = orderBook.AddLimit(side, price, quantity);
                AddResult r2 = referenceBook.AddLimit(side, price, quantity);

                if (r1.id.has_value())
                    orderIds.push_back(r1.id.value());

                EXPECT_EQ(r1.id, r2.id);
                EXPECT_EQ(r1.trades, r2.trades);

            }
            else if (actionNumber < 85) // cancel
            {
                if (orderIds.empty())
                    continue;
                if (pickValidIdDist(gen))
                {

                    std::uniform_int_distribution<std::size_t> indexDist(0, orderIds.size() - 1);
                    OrderId randomId = orderIds[indexDist(gen)];

                    bool b1 = orderBook.Cancel(randomId);
                    bool b2 = referenceBook.Cancel(randomId);

                    EXPECT_EQ(b1, b2);
                }
                else
                {
                    bool b1 = orderBook.Cancel(i + 20000);
                    bool b2 = referenceBook.Cancel(i + 20000);

                    EXPECT_EQ(b1, b2);
                }
            }
            else if(actionNumber < 95) // market order
            {
                Quantity quantity = quantityDist(gen);
                Side side = static_cast<Side>(sideDist(gen));

                AddResult r1 = orderBook.AddMarket(side, quantity);
                AddResult r2 = referenceBook.AddMarket(side, quantity);

                if (r1.id.has_value())
                    orderIds.push_back(r1.id.value());

                EXPECT_EQ(r1.id, r2.id);
                EXPECT_EQ(r1.trades, r2.trades);
            }
            else // invalid order
            {
                Quantity qty = 100;
                Price price = 0;

                if (invalidQty(gen))
                {
                    qty = 0;
                    price = 10000;
                }

                Side side = static_cast<Side>(sideDist(gen));

                AddResult r1 = orderBook.AddLimit(side, price, qty);
                AddResult r2 = referenceBook.AddLimit(side, price, qty);

                if (r1.id.has_value())
                    orderIds.push_back(r1.id.value());

                EXPECT_EQ(r1.id, r2.id);
                EXPECT_EQ(r1.trades, r2.trades);
            }
            
            CompareBooks(orderBook, referenceBook, 10000, 10005);

            if (HasFailure())
                break;
        }

        if (HasFailure())
                break;
    }
}