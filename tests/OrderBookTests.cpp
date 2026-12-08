#include <gtest/gtest.h>
#include "orderbook/OrderBook.hpp"
#include "ReferenceBook.hpp"

// Price band used by every test book: $50.00 to $300.00 in ticks
constexpr Price kMinPrice = 5000;
constexpr Price kMaxPrice = 30000;

TEST(OrderBook, EmptyBookHasNoPrices)
{
    OrderBook book(kMinPrice, kMaxPrice);
    EXPECT_FALSE(book.BestBid().has_value());
    EXPECT_FALSE(book.BestAsk().has_value());
    EXPECT_EQ(book.VolumeAt(Side::Buy, 15000), 0u);
}

TEST(OrderBook, OneBuyLimitRests)
{
    OrderBook book(kMinPrice, kMaxPrice);
    AddResult result = book.AddLimit(Side::Buy, 15000, 1u);

    EXPECT_EQ(book.BestBid(), 15000);
    EXPECT_EQ(result.trades.size(), 0u);
    EXPECT_EQ(result.id, 1);

}

TEST(OrderBook, TwoBuysAtDifferentPrices)
{
    OrderBook book(kMinPrice, kMaxPrice);
    book.AddLimit(Side::Buy, 14000, 1u);
    book.AddLimit(Side::Buy, 15000, 1u);

    EXPECT_EQ(book.BestBid(), 15000);

    book.AddLimit(Side::Sell, 17000, 1u);
    book.AddLimit(Side::Sell, 16000, 1u);

    EXPECT_EQ(book.BestAsk(), 16000);
}

TEST(OrderBook, VolumeAtEqualsTotalRestingShares)
{
    OrderBook book(kMinPrice, kMaxPrice);
    book.AddLimit(Side::Buy, 15000, 100u);
    book.AddLimit(Side::Buy, 15000, 300u);

    EXPECT_EQ(book.VolumeAt(Side::Buy, 15000), 400u);
}

TEST(OrderBook, BuyBelowBestAskDoesNotTrade)
{
    OrderBook book(kMinPrice, kMaxPrice);
    book.AddLimit(Side::Sell, 16000, 100u);
    book.AddLimit(Side::Buy, 14000, 100u);

    EXPECT_EQ(book.VolumeAt(Side::Sell, 16000), 100);
    EXPECT_EQ(book.VolumeAt(Side::Buy, 14000), 100);
}

TEST(OrderBook, IdsKeepGoingUp)
{
    OrderBook book(kMinPrice, kMaxPrice);

    OrderId currentId = 1;
    for (std::size_t i = 0; i < 10; i++)
    {
        Side side = (i % 2 == 0) ? Side::Buy : Side::Sell;
        Price price = 10000;
        if (side == Side::Sell)
            price = 12000;
        AddResult result = book.AddLimit(side, price, 100u);

        EXPECT_EQ(result.id, currentId);
        currentId++;
    }
}

TEST(OrderBook, VolumeAtEmptyLevelReturnsZeroOnNonEmptyBook)
{
    OrderBook book(kMinPrice, kMaxPrice);
    book.AddLimit(Side::Sell, 16000, 100u);

    EXPECT_EQ(book.VolumeAt(Side::Sell, 15000), 0);
    EXPECT_EQ(book.VolumeAt(Side::Buy, 15000), 0);
}

TEST(OrderBook, QueryDoesNotChangeBook)
{
    OrderBook book(kMinPrice, kMaxPrice);
    book.AddLimit(Side::Buy, 15000, 100u);
    book.VolumeAt(Side::Buy, 16000);

    book.AddLimit(Side::Sell, 18000, 100u);
    book.VolumeAt(Side::Sell, 17000);

    EXPECT_EQ(book.BestBid(), 15000);
    EXPECT_EQ(book.BestAsk(), 18000);
}

TEST(OrderBook, BuyAtBestAskFullyFills)
{
    OrderBook book(kMinPrice, kMaxPrice);
    AddResult sell = book.AddLimit(Side::Sell, 16000, 100u);
    AddResult buy = book.AddLimit(Side::Buy, 16000, 100u);

    EXPECT_TRUE(sell.trades.empty());

    ASSERT_EQ(buy.trades.size(), 1u);

    const Trade& t = buy.trades[0];
    EXPECT_EQ(t.buyId, 2u);
    EXPECT_EQ(t.sellId, 1u);
    EXPECT_EQ(t.price, 16000);
    EXPECT_EQ(t.quantity, 100u);
}

TEST(OrderBook, TradeHappensAtRestingPrice)
{
    OrderBook book(kMinPrice, kMaxPrice);
    book.AddLimit(Side::Sell, 10000, 100u);
    AddResult buy = book.AddLimit(Side::Buy, 12000, 100u);


    ASSERT_EQ(buy.trades.size(), 1u);
    EXPECT_EQ(buy.trades[0].price, 10000);
}

TEST(OrderBook, PartialFillLeavesRemainderResting)
{
    OrderBook book(kMinPrice, kMaxPrice);
    AddResult buy = book.AddLimit(Side::Buy, 12000, 50u);
    AddResult sell = book.AddLimit(Side::Sell, 10000, 100u);
    
    ASSERT_EQ(sell.trades.size(), 1u);
    EXPECT_EQ(sell.trades[0].price, 12000);
    
    const Order* sellOrder = book.GetOrder(sell.id.value());
    ASSERT_NE(sellOrder, nullptr);
    EXPECT_EQ(sellOrder->quantity, 50u);

    EXPECT_EQ(book.GetOrder(buy.id.value()), nullptr); // filled, not in book
}

TEST(OrderBook, PartialFillOfRestingOrder)
{
    OrderBook book(kMinPrice, kMaxPrice);
    AddResult buy = book.AddLimit(Side::Buy, 12000, 100u);
    AddResult sell = book.AddLimit(Side::Sell, 10000, 50u);
    
    ASSERT_EQ(sell.trades.size(), 1u);
    EXPECT_EQ(sell.trades[0].price, 12000);
    
    const Order* buyOrder = book.GetOrder(buy.id.value());
    ASSERT_NE(buyOrder, nullptr);
    EXPECT_EQ(buyOrder->quantity, 50u);

    EXPECT_EQ(book.GetOrder(sell.id.value()), nullptr); // filled, not in book
}

TEST(OrderBook, FifoWithinLevel)
{
    OrderBook book(kMinPrice, kMaxPrice);
    AddResult s1 = book.AddLimit(Side::Sell, 10000, 100u);
    AddResult s2 = book.AddLimit(Side::Sell, 10000, 50u);
    AddResult b1 = book.AddLimit(Side::Buy, 10000, 150u);

    ASSERT_EQ(b1.trades.size(), 2u);

    EXPECT_EQ(b1.trades[0].sellId, s1.id.value());
    EXPECT_EQ(b1.trades[0].quantity, 100u);

    EXPECT_EQ(b1.trades[1].sellId, s2.id.value());
    EXPECT_EQ(b1.trades[1].quantity, 50u);
}

TEST(OrderBook, SweepsMultipleLevels)
{
    OrderBook book(kMinPrice, kMaxPrice);
    book.AddLimit(Side::Sell, 16000, 100u);
    book.AddLimit(Side::Sell, 16100, 50u);
    book.AddLimit(Side::Sell, 16200, 50u);
    AddResult b1 = book.AddLimit(Side::Buy, 16100, 200u);

    ASSERT_EQ(b1.trades.size(), 2u);

    EXPECT_EQ(b1.trades[0].price, 16000);
    EXPECT_EQ(b1.trades[1].price, 16100);
    EXPECT_EQ(book.VolumeAt(Side::Sell, 16200), 50u);
    EXPECT_EQ(book.BestBid(), 16100);
    EXPECT_EQ(book.BestAsk(), 16200);
}

TEST(OrderBook, CancelRemovesOrder)
{
    OrderBook book(kMinPrice, kMaxPrice);
    AddResult buy = book.AddLimit(Side::Buy, 12000, 50u);
    bool cancelResult = book.Cancel(buy.id.value());

    EXPECT_TRUE(cancelResult);
    EXPECT_EQ(book.VolumeAt(Side::Buy, 12000), 0);
    EXPECT_FALSE(book.BestBid().has_value());
    EXPECT_EQ(book.GetOrder(buy.id.value()), nullptr);
}

TEST(OrderBook, CancelUnknownIdReturnsFalse)
{
    OrderBook book(kMinPrice, kMaxPrice);
    AddResult buy = book.AddLimit(Side::Buy, 12000, 50u);
    bool cancelResult = book.Cancel(buy.id.value() + 5);

    EXPECT_FALSE(cancelResult);
}

TEST(OrderBook, CancelTwiceReturnsFalse)
{
    OrderBook book(kMinPrice, kMaxPrice);
    AddResult buy = book.AddLimit(Side::Buy, 12000, 50u);
    bool c1 = book.Cancel(buy.id.value());
    bool c2 = book.Cancel(buy.id.value());

    EXPECT_TRUE(c1);
    EXPECT_FALSE(c2);
}

TEST(OrderBook, CancelFilledOrderReturnsFalse)
{
    OrderBook book(kMinPrice, kMaxPrice);
    AddResult buy = book.AddLimit(Side::Buy, 12000, 50u);
    AddResult sell = book.AddLimit(Side::Sell, 11000, 100u);

    EXPECT_EQ(sell.trades.size(), 1u);

    bool c1 = book.Cancel(buy.id.value());
    
    EXPECT_FALSE(c1);
};

TEST(OrderBook, CancelLeavesOtherOrdersAtLevel)
{
    OrderBook book(kMinPrice, kMaxPrice);
    AddResult b1 = book.AddLimit(Side::Buy, 12000, 50u);
    AddResult b2 = book.AddLimit(Side::Buy, 12000, 50u);

    book.Cancel(b1.id.value());
    
    EXPECT_EQ(book.VolumeAt(Side::Buy, 12000), 50u);
    EXPECT_EQ(book.BestBid(), 12000);
    EXPECT_EQ(book.GetOrder(b1.id.value()), nullptr);
    EXPECT_NE(book.GetOrder(b2.id.value()), nullptr);

    // b2 still matchable, so lets sell trade with it
    AddResult sell = book.AddLimit(Side::Sell, 12000, 50u);
    ASSERT_EQ(sell.trades.size(), 1u);
    EXPECT_EQ(sell.trades[0].buyId, b2.id.value());
}

TEST(OrderBook, CancelledOrderDoesNotMatch)
{
    OrderBook book(kMinPrice, kMaxPrice);
    AddResult sell = book.AddLimit(Side::Sell, 12000, 50u);

    bool c1 = book.Cancel(sell.id.value());
    ASSERT_TRUE(c1);

    AddResult b2 = book.AddLimit(Side::Buy, 13000, 50u);

    EXPECT_TRUE(b2.trades.empty());
    EXPECT_EQ(book.BestBid(), 13000);
}

TEST(OrderBook, CancelBestBidMovesToNextLevel)
{
    OrderBook book(kMinPrice, kMaxPrice);
    AddResult b1 = book.AddLimit(Side::Buy, 10000, 100u);

    EXPECT_EQ(book.BestBid(), 10000);

    book.AddLimit(Side::Buy, 9000, 100u);

    bool cancelSuccess = book.Cancel(*b1.id);
    EXPECT_TRUE(cancelSuccess);
    EXPECT_EQ(book.BestBid(), 9000);
}

TEST(OrderBook, CancelLastOrderAtLevel)
{
    OrderBook book(kMinPrice, kMaxPrice);
    book.AddLimit(Side::Buy, 10000, 25u);
    book.AddLimit(Side::Buy, 10000, 50u);
    AddResult b3 = book.AddLimit(Side::Buy, 11000, 100u);

    EXPECT_EQ(book.BestBid(), 11000);
    ASSERT_TRUE(b3.id.has_value());
    bool c = book.Cancel(b3.id.value());

    EXPECT_TRUE(c); 
    EXPECT_EQ(book.BestBid(), 10000);
}

TEST(OrderBook, CancelOrderAtOldPrice)
{
    OrderBook book(kMinPrice, kMaxPrice);
    AddResult b1 = book.AddLimit(Side::Buy, 10000, 25u);
    book.AddLimit(Side::Buy, 11000, 50u);

    ASSERT_TRUE(b1.id.has_value());
    bool c = book.Cancel(b1.id.value());

    EXPECT_TRUE(c);
    EXPECT_EQ(book.VolumeAt(Side::Buy, 11000), 50u);
    EXPECT_EQ(book.VolumeAt(Side::Buy, 10000), 0u);
}

TEST(OrderBook, CancelPartiallyFilledOrder)
{
    OrderBook book(kMinPrice, kMaxPrice);
    AddResult b1 = book.AddLimit(Side::Buy, 10000, 500u);
    book.AddLimit(Side::Sell, 9000, 50u);

    EXPECT_EQ(book.VolumeAt(Side::Buy, 10000), 450u);
    ASSERT_TRUE(b1.id.has_value());
    EXPECT_TRUE(book.Cancel(b1.id.value()));

    EXPECT_EQ(book.VolumeAt(Side::Buy, 10000), 0u);
    EXPECT_EQ(book.BestBid(), std::nullopt);
}

TEST(OrderBook, MarketBuyFillsAskInPriceOrder)
{
    OrderBook book(kMinPrice, kMaxPrice);
    book.AddLimit(Side::Sell, 10100, 100u);
    book.AddLimit(Side::Sell, 10200, 100u);
    AddResult marketBuy = book.AddMarket(Side::Buy, 200u);

    ASSERT_EQ(marketBuy.trades.size(), 2u);
    EXPECT_EQ(marketBuy.trades[0].price, 10100);
    EXPECT_EQ(marketBuy.trades[1].price, 10200);
}

TEST(OrderBook, MarketSellFillsBidsInPriceOrder)
{
    OrderBook book(kMinPrice, kMaxPrice);
    book.AddLimit(Side::Buy, 10100, 100u);
    book.AddLimit(Side::Buy, 10200, 100u);
    AddResult marketSell = book.AddMarket(Side::Sell, 200u);

    ASSERT_EQ(marketSell.trades.size(), 2u);
    EXPECT_EQ(marketSell.trades[0].price, 10200);
    EXPECT_EQ(marketSell.trades[1].price, 10100);
}

TEST(OrderBook, MarketOrderLeftoverDoesNotRest)
{
    OrderBook book(kMinPrice, kMaxPrice);
    book.AddLimit(Side::Sell, 10000, 50u);
    AddResult marketBuy = book.AddMarket(Side::Buy, 80u);

    ASSERT_FALSE(marketBuy.trades.empty());
    EXPECT_EQ(marketBuy.trades[0].price, 10000);
    EXPECT_EQ(marketBuy.trades[0].quantity, 50u);

    EXPECT_FALSE(book.BestAsk().has_value());
    EXPECT_FALSE(book.BestBid().has_value());
}

TEST(OrderBook, MarketOrderIntoEmptySideMakesNoTrades)
{
    OrderBook book(kMinPrice, kMaxPrice);
    AddResult marketBuy = book.AddMarket(Side::Buy, 200u);

    EXPECT_TRUE(marketBuy.trades.empty());
    EXPECT_FALSE(book.BestAsk().has_value());
    EXPECT_FALSE(book.BestBid().has_value());
}

TEST(OrderBook, MarketOrderGetsIdButDoesNotRest)
{
    OrderBook book(kMinPrice, kMaxPrice);
    book.AddLimit(Side::Sell, 10000, 50u);
    AddResult marketBuy = book.AddMarket(Side::Buy, 200u);
    AddResult sell = book.AddLimit(Side::Sell, 12000, 50u);

    EXPECT_EQ(marketBuy.id.value(), 2u);
    EXPECT_EQ(*sell.id, *marketBuy.id + 1);

    EXPECT_EQ(book.GetOrder(*marketBuy.id), nullptr);
    EXPECT_FALSE(book.Cancel(*marketBuy.id));
}

TEST(OrderBook, MarketOrderTradesAtRestingPrice)
{
    OrderBook book(kMinPrice, kMaxPrice);
    book.AddLimit(Side::Sell, 10000, 50u);
    AddResult marketBuy = book.AddMarket(Side::Buy, 100);

    ASSERT_EQ(marketBuy.trades.size(), 1u);
    EXPECT_EQ(marketBuy.trades[0].price, 10000);
}

TEST(OrderBook, ZeroQuantityLimitIsRejected)
{
    OrderBook book(kMinPrice, kMaxPrice);
    book.AddLimit(Side::Sell, 10000, 100u);
    AddResult buy = book.AddLimit(Side::Buy, 10000, 0u);

    EXPECT_FALSE(buy.id.has_value());
    EXPECT_TRUE(buy.trades.empty());
    EXPECT_EQ(book.VolumeAt(Side::Sell, 10000), 100u);
}

TEST(OrderBook, ZeroQuantityMarketIsRejected)
{
    OrderBook book(kMinPrice, kMaxPrice);
    book.AddLimit(Side::Sell, 10000, 100u);
    AddResult marketBuy = book.AddMarket(Side::Buy, 0u);

    EXPECT_FALSE(marketBuy.id.has_value());
    EXPECT_TRUE(marketBuy.trades.empty());
    EXPECT_EQ(book.VolumeAt(Side::Sell, 10000), 100u);
}

TEST(OrderBook, NonPositiveLimitPriceIsRejected)
{
    OrderBook book(kMinPrice, kMaxPrice);
    book.AddLimit(Side::Buy, 10000, 200u);
    AddResult bad1 = book.AddLimit(Side::Sell, -100, 100u);
    AddResult bad2 = book.AddLimit(Side::Sell, 0, 100u);
    AddResult validBuy = book.AddLimit(Side::Buy, 5000, 100u);

    EXPECT_FALSE(bad1.id.has_value());
    EXPECT_TRUE(bad1.trades.empty());
    
    EXPECT_FALSE(bad2.id.has_value());
    EXPECT_TRUE(bad2.trades.empty());

    EXPECT_EQ(*validBuy.id, 2u);
}

TEST(OrderBook, SlotReuse)
{
    OrderBook book(kMinPrice, kMaxPrice);
    AddResult b1 = book.AddLimit(Side::Buy, 20000, 100u);
    
    ASSERT_TRUE(b1.id.has_value());
    book.Cancel(b1.id.value());
    
    AddResult b2 = book.AddLimit(Side::Buy, 20000, 50u);
    EXPECT_EQ(book.GetOrder(b1.id.value()), nullptr);
    
    ASSERT_TRUE(b2.id.has_value());
    const Order* o2 = book.GetOrder(b2.id.value());
    ASSERT_NE(o2, nullptr);
    EXPECT_EQ(o2->quantity, 50u);

    EXPECT_EQ(book.VolumeAt(Side::Buy, 20000), 50u);

    AddResult s1 = book.AddLimit(Side::Sell, 15000, 100u);
    ASSERT_EQ(s1.trades.size(), 1u);
    EXPECT_EQ(s1.trades[0].buyId, b2.id.value());
}

TEST(OrderBook, SlotGrowth)
{
    // Reserve 2 slots so the pool has to grow many times
    OrderBook book(kMinPrice, kMaxPrice, 2);
    constexpr int kOrders = 1000;
    constexpr Price kBasePrice = 10000;
    constexpr int kLevels = 5;
    constexpr Quantity kQty = 10u;

    // Rest 1000 bids spread over 5 price levels
    std::vector<OrderId> ids;
    for (int i = 0; i < kOrders; i++)
    {
        AddResult r = book.AddLimit(Side::Buy, kBasePrice + i % kLevels, kQty);
        ASSERT_TRUE(r.id.has_value());
        ASSERT_TRUE(r.trades.empty());
        ids.push_back(r.id.value());
    }

    // Cancel every other one: 500 freed slots, 100 orders left per level
    for (int i = 0; i < kOrders; i += 2)
        EXPECT_TRUE(book.Cancel(ids[i]));

    for (int level = 0; level < kLevels; level++)
        EXPECT_EQ(book.VolumeAt(Side::Buy, kBasePrice + level), 100u * kQty);

    // Add 500 more: these reuse the freed slots
    for (int i = 0; i < kOrders / 2; i++)
    {
        AddResult r = book.AddLimit(Side::Buy, kBasePrice + i % kLevels, kQty);
        ASSERT_TRUE(r.id.has_value());
        ids.push_back(r.id.value());
    }

    for (int level = 0; level < kLevels; level++)
        EXPECT_EQ(book.VolumeAt(Side::Buy, kBasePrice + level), 200u * kQty);

    // Cancelled ids stay gone even though their slots were reused
    for (int i = 0; i < kOrders; i += 2)
        EXPECT_EQ(book.GetOrder(ids[i]), nullptr);

    // Sweep the whole book with one market sell
    constexpr int kLive = kOrders / 2 + kOrders / 2;
    AddResult sweep = book.AddMarket(Side::Sell, kLive * kQty);
    ASSERT_EQ(sweep.trades.size(), static_cast<std::size_t>(kLive));

    Quantity traded = 0;
    for (std::size_t i = 0; i < sweep.trades.size(); i++)
    {
        traded += sweep.trades[i].quantity;

        if (i == 0)
            continue;

        // Best price first; same price trades in time order (ids increase)
        const Trade& prev = sweep.trades[i - 1];
        const Trade& curr = sweep.trades[i];
        EXPECT_GE(prev.price, curr.price);
        if (prev.price == curr.price)
        {
            EXPECT_LT(prev.buyId, curr.buyId);
        }
    }
    EXPECT_EQ(traded, kLive * kQty);

    EXPECT_EQ(book.BestBid(), std::nullopt);
    for (int level = 0; level < kLevels; level++)
        EXPECT_EQ(book.VolumeAt(Side::Buy, kBasePrice + level), 0u);
}

TEST(OrderBook, FullWorkedExample)
{
    OrderBook book(kMinPrice, kMaxPrice);

    // Starting book
    OrderId b1 = *book.AddLimit(Side::Buy, 15000, 200u).id;
    OrderId b2 = *book.AddLimit(Side::Buy, 15000, 150u).id;
    OrderId b3 = *book.AddLimit(Side::Buy, 15000, 50u).id;
    book.AddLimit(Side::Buy, 14999, 100u);
    book.AddLimit(Side::Buy, 14998, 700u);

    OrderId a1 = *book.AddLimit(Side::Sell, 15001, 300u).id;
    OrderId a2 = *book.AddLimit(Side::Sell, 15002, 200u).id;
    book.AddLimit(Side::Sell, 15003, 500u);

    ASSERT_EQ(book.BestBid(), 15000);
    ASSERT_EQ(book.BestAsk(), 15001);
    ASSERT_EQ(book.VolumeAt(Side::Buy, 15000), 400u);

    // Step 1: buy limit 250 @ 150.00 rests at the back of the queue
    AddResult step1 = book.AddLimit(Side::Buy, 15000, 250u);
    OrderId b4 = *step1.id;

    EXPECT_TRUE(step1.trades.empty());
    EXPECT_EQ(book.VolumeAt(Side::Buy, 15000), 650u);
    EXPECT_EQ(book.BestBid(), 15000);

    // Step 2: buy limit 400 @ 150.02 sweeps A1 and part of A2
    AddResult step2 = book.AddLimit(Side::Buy, 15002, 400u);
    OrderId b5 = *step2.id;

    ASSERT_EQ(step2.trades.size(), 2u);
    EXPECT_EQ(step2.trades[0].buyId, b5);
    EXPECT_EQ(step2.trades[0].sellId, a1);
    EXPECT_EQ(step2.trades[0].price, 15001);
    EXPECT_EQ(step2.trades[0].quantity, 300u);

    EXPECT_EQ(step2.trades[1].buyId, b5);
    EXPECT_EQ(step2.trades[1].sellId, a2);
    EXPECT_EQ(step2.trades[1].price, 15002);
    EXPECT_EQ(step2.trades[1].quantity, 100u);

    EXPECT_EQ(book.VolumeAt(Side::Sell, 15001), 0u);
    EXPECT_EQ(book.VolumeAt(Side::Sell, 15002), 100u);
    EXPECT_EQ(book.BestAsk(), 15002);
    EXPECT_EQ(book.GetOrder(b5), nullptr);
    EXPECT_EQ(book.GetOrder(a1), nullptr);
    EXPECT_EQ(book.BestBid(), 15000);

    // Step 3: market sell 500 takes B1, B2, B3, then 100 of B4
    AddResult step3 = book.AddMarket(Side::Sell, 500u);
    OrderId marketSell = *step3.id;

    const OrderId expectedBuyIds[] = { b1, b2, b3, b4 };
    const Quantity expectedQuantities[] = { 200u, 150u, 50u, 100u };

    ASSERT_EQ(step3.trades.size(), 4u);
    for (size_t i = 0; i < step3.trades.size(); i++)
    {
        EXPECT_EQ(step3.trades[i].buyId, expectedBuyIds[i]);
        EXPECT_EQ(step3.trades[i].sellId, marketSell);
        EXPECT_EQ(step3.trades[i].price, 15000);
        EXPECT_EQ(step3.trades[i].quantity, expectedQuantities[i]);
    }

    ASSERT_NE(book.GetOrder(b4), nullptr);
    EXPECT_EQ(book.GetOrder(b4)->quantity, 150u);
    EXPECT_EQ(book.VolumeAt(Side::Buy, 15000), 150u);
    EXPECT_EQ(book.BestBid(), 15000);

    // Step 4: cancel B4 empties the 150.00 level
    EXPECT_TRUE(book.Cancel(b4));
    EXPECT_EQ(book.VolumeAt(Side::Buy, 15000), 0u);
    EXPECT_EQ(book.BestBid(), 14999);
    EXPECT_EQ(book.BestAsk(), 15002);
}

TEST(OrderBook, OrdersAtMinMaxPriceAccepted)
{
    OrderBook book(5000, 30000);

    AddResult s1 = book.AddLimit(Side::Buy, 5000, 100u);
    AddResult s2 = book.AddLimit(Side::Buy, 30000, 100u);
    AddResult s3 = book.AddLimit(Side::Buy, 30001, 100u);

    EXPECT_TRUE(s1.id.has_value());
    EXPECT_TRUE(s2.id.has_value());
    EXPECT_FALSE(s3.id.has_value());
}

TEST(OrderBook, VolumeAtOutsidePriceBand)
{
    OrderBook book(5000, 30000);
    EXPECT_EQ(book.VolumeAt(Side::Buy, 0), 0);
    EXPECT_EQ(book.VolumeAt(Side::Buy, 4999), 0);
    EXPECT_EQ(book.VolumeAt(Side::Buy, 30001), 0);
}

TEST(OrderBook, CancelBestAskMovesUp)
{
    OrderBook book(5000, 30000);
    AddResult s1 = book.AddLimit(Side::Sell, 16000, 100u);
    AddResult s2 = book.AddLimit(Side::Sell, 16100, 100u);
    AddResult s3 = book.AddLimit(Side::Sell, 16300, 100u);
    
    book.Cancel(*s1.id);
    EXPECT_EQ(book.BestAsk(), 16100);
    book.Cancel(*s2.id);
    EXPECT_EQ(book.BestAsk(), 16300);
}

TEST(OrderBook, SideEmptiedThenRefilled)
{
    OrderBook book(5000, 30000);
    AddResult s1 = book.AddLimit(Side::Buy, 15000, 100u);

    book.Cancel(s1.id.value());
    EXPECT_EQ(book.BestBid(), std::nullopt);
    
    AddResult s2 = book.AddLimit(Side::Buy, 12000, 100u);
    EXPECT_EQ(book.BestBid(), 12000);
}

TEST(OrderBook, SideEmptiedByFillsThenRefilled)
{
    OrderBook book(5000, 30000);
    AddResult s1 = book.AddLimit(Side::Sell, 16000, 100u);

    book.AddMarket(Side::Buy, 100u);

    EXPECT_EQ(book.BestAsk(), std::nullopt);
    
    AddResult s2 = book.AddLimit(Side::Sell, 17000, 100u);
    EXPECT_EQ(book.BestAsk(), 17000);

}

TEST(OrderBook, BelowBandRejected)
{
    OrderBook book(5000, 30000);
    AddResult s1 = book.AddLimit(Side::Buy, 4999, 100u);
    AddResult s2 = book.AddLimit(Side::Buy, 6000, 100u);

    EXPECT_FALSE(s1.id.has_value());
    EXPECT_TRUE(s2.id.has_value() && s2.id.value() == 1);
}

TEST(OrderBook, ReversedBandThrows)
{
    EXPECT_THROW(OrderBook book(30000, 5000), std::invalid_argument);
}

TEST(ReferenceBook, FullWorkedExample)
{
    ReferenceBook book;

    // Starting book
    OrderId b1 = *book.AddLimit(Side::Buy, 15000, 200u).id;
    OrderId b2 = *book.AddLimit(Side::Buy, 15000, 150u).id;
    OrderId b3 = *book.AddLimit(Side::Buy, 15000, 50u).id;
    book.AddLimit(Side::Buy, 14999, 100u);
    book.AddLimit(Side::Buy, 14998, 700u);

    OrderId a1 = *book.AddLimit(Side::Sell, 15001, 300u).id;
    OrderId a2 = *book.AddLimit(Side::Sell, 15002, 200u).id;
    book.AddLimit(Side::Sell, 15003, 500u);

    ASSERT_EQ(book.BestBid(), 15000);
    ASSERT_EQ(book.BestAsk(), 15001);
    ASSERT_EQ(book.VolumeAt(Side::Buy, 15000), 400u);

    // Step 1: buy limit 250 @ 150.00 rests at the back of the queue
    AddResult step1 = book.AddLimit(Side::Buy, 15000, 250u);
    OrderId b4 = *step1.id;

    EXPECT_TRUE(step1.trades.empty());
    EXPECT_EQ(book.VolumeAt(Side::Buy, 15000), 650u);
    EXPECT_EQ(book.BestBid(), 15000);

    // Step 2: buy limit 400 @ 150.02 sweeps A1 and part of A2
    AddResult step2 = book.AddLimit(Side::Buy, 15002, 400u);
    OrderId b5 = *step2.id;

    ASSERT_EQ(step2.trades.size(), 2u);
    EXPECT_EQ(step2.trades[0].buyId, b5);
    EXPECT_EQ(step2.trades[0].sellId, a1);
    EXPECT_EQ(step2.trades[0].price, 15001);
    EXPECT_EQ(step2.trades[0].quantity, 300u);

    EXPECT_EQ(step2.trades[1].buyId, b5);
    EXPECT_EQ(step2.trades[1].sellId, a2);
    EXPECT_EQ(step2.trades[1].price, 15002);
    EXPECT_EQ(step2.trades[1].quantity, 100u);

    EXPECT_EQ(book.VolumeAt(Side::Sell, 15001), 0u);
    EXPECT_EQ(book.VolumeAt(Side::Sell, 15002), 100u);
    EXPECT_EQ(book.BestAsk(), 15002);
    EXPECT_EQ(book.GetOrder(b5), nullptr);
    EXPECT_EQ(book.GetOrder(a1), nullptr);
    EXPECT_EQ(book.BestBid(), 15000);

    // Step 3: market sell 500 takes B1, B2, B3, then 100 of B4
    AddResult step3 = book.AddMarket(Side::Sell, 500u);
    OrderId marketSell = *step3.id;

    const OrderId expectedBuyIds[] = { b1, b2, b3, b4 };
    const Quantity expectedQuantities[] = { 200u, 150u, 50u, 100u };

    ASSERT_EQ(step3.trades.size(), 4u);
    for (size_t i = 0; i < step3.trades.size(); i++)
    {
        EXPECT_EQ(step3.trades[i].buyId, expectedBuyIds[i]);
        EXPECT_EQ(step3.trades[i].sellId, marketSell);
        EXPECT_EQ(step3.trades[i].price, 15000);
        EXPECT_EQ(step3.trades[i].quantity, expectedQuantities[i]);
    }

    ASSERT_NE(book.GetOrder(b4), nullptr);
    EXPECT_EQ(book.GetOrder(b4)->quantity, 150u);
    EXPECT_EQ(book.VolumeAt(Side::Buy, 15000), 150u);
    EXPECT_EQ(book.BestBid(), 15000);

    // Step 4: cancel B4 empties the 150.00 level
    EXPECT_TRUE(book.Cancel(b4));
    EXPECT_EQ(book.VolumeAt(Side::Buy, 15000), 0u);
    EXPECT_EQ(book.BestBid(), 14999);
    EXPECT_EQ(book.BestAsk(), 15002);
}
TEST(ReferenceBook, FifoWithinLevel)
{
    ReferenceBook book;
    AddResult s1 = book.AddLimit(Side::Sell, 10000, 100u);
    AddResult s2 = book.AddLimit(Side::Sell, 10000, 50u);
    AddResult b1 = book.AddLimit(Side::Buy, 10000, 150u);

    ASSERT_EQ(b1.trades.size(), 2u);

    EXPECT_EQ(b1.trades[0].sellId, s1.id.value());
    EXPECT_EQ(b1.trades[0].quantity, 100u);

    EXPECT_EQ(b1.trades[1].sellId, s2.id.value());
    EXPECT_EQ(b1.trades[1].quantity, 50u);
}

TEST(ReferenceBook, CancelPartiallyFilledOrder)
{
    ReferenceBook book;
    AddResult b1 = book.AddLimit(Side::Buy, 10000, 500u);
    book.AddLimit(Side::Sell, 9000, 50u);

    EXPECT_EQ(book.VolumeAt(Side::Buy, 10000), 450u);
    ASSERT_TRUE(b1.id.has_value());
    EXPECT_TRUE(book.Cancel(b1.id.value()));

    EXPECT_EQ(book.VolumeAt(Side::Buy, 10000), 0u);
    EXPECT_EQ(book.BestBid(), std::nullopt);
}

TEST(ReferenceBook, MarketBuySweepsLevelsInPriceOrder)
{
    ReferenceBook book;
    book.AddLimit(Side::Sell, 10200, 100u);
    book.AddLimit(Side::Sell, 10100, 100u);
    book.AddLimit(Side::Sell, 10300, 100u);
    AddResult marketBuy = book.AddMarket(Side::Buy, 250u);

    ASSERT_EQ(marketBuy.trades.size(), 3u);
    EXPECT_EQ(marketBuy.trades[0].price, 10100);
    EXPECT_EQ(marketBuy.trades[1].price, 10200);
    EXPECT_EQ(marketBuy.trades[2].price, 10300);
    EXPECT_EQ(marketBuy.trades[2].quantity, 50u);

    EXPECT_EQ(book.VolumeAt(Side::Sell, 10300), 50u);
    EXPECT_EQ(book.BestAsk(), 10300);
    EXPECT_EQ(book.BestBid(), std::nullopt);
}