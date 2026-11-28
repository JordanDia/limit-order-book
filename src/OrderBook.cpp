#include "orderbook/OrderBook.hpp"
#include <algorithm>
#include <limits>


OrderBook::OrderBook(std::size_t expectedOrders)
{
    m_orderIndex.reserve(expectedOrders);
}

AddResult OrderBook::AddLimit(Side side, Price price, Quantity qty)
{
    if (qty == 0 || price <= 0)
        return { std::nullopt, {} };

    AddResult result { m_nextId, {} };
    
    Order order { m_nextId, side, price, qty };
    
    MatchIncoming(order, result.trades);

    if (order.quantity > 0)
    {

        if (side == Side::Buy)
        {
            auto [levelIt, inserted] = m_bids.try_emplace(price);
            auto& level = levelIt->second;
            level.push_back(order);

            OrderLocation loc {};
            loc.side = side;
            loc.bidLevel = levelIt;
            loc.it = std::prev(level.end());
            m_orderIndex[m_nextId] = loc;
        }
        else
        {
            auto [levelIt, inserted] = m_asks.try_emplace(price);
            auto& level = levelIt->second;
            level.push_back(order);

            OrderLocation loc {};
            loc.side = side;
            loc.askLevel = levelIt;
            loc.it = std::prev(level.end());
            m_orderIndex[m_nextId] = loc;
        }
    }
    
    m_nextId++;
    return result;
}

AddResult OrderBook::AddMarket(Side side, Quantity qty)
{
    if (qty == 0)
        return { std::nullopt, {} };

    AddResult result { m_nextId, {} };
    Price price = (side == Side::Buy) ? std::numeric_limits<Price>::max() : std::numeric_limits<Price>::min();
    Order order { m_nextId, side, price, qty };

    MatchIncoming(order, result.trades);

    m_nextId++;
    return result;
}

bool OrderBook::Cancel(OrderId id)
{
    auto found = m_orderIndex.find(id);
    if (found == m_orderIndex.end())
        return false;

    OrderLocation& loc = found->second;

    auto removeFrom = [&](auto& book, auto levelIt)
    {
        auto& level = levelIt->second;
        level.erase(loc.it);
        
        if (level.empty())
            book.erase(levelIt);
    };

    if (loc.side == Side::Buy)
        removeFrom(m_bids, loc.bidLevel);
    else
        removeFrom(m_asks, loc.askLevel);

    m_orderIndex.erase(found);
    return true;
}

std::optional<Price> OrderBook::BestBid() const
{
    auto beginIt = m_bids.begin();

    if (beginIt != m_bids.end())
        return beginIt->first;

    return std::nullopt;
}

std::optional<Price> OrderBook::BestAsk() const
{
    auto beginIt = m_asks.begin();

    if (beginIt != m_asks.end())
        return beginIt->first;

    return std::nullopt;
}

Quantity OrderBook::VolumeAt(Side side, Price price) const
{
    Quantity total = 0;
    if (side == Side::Buy)
    {
        auto level = m_bids.find(price);

        if (level == m_bids.end())
            return 0;

        for (const auto& order : level->second)
        {
            total += order.quantity;
        }
    }
    else
    {
        auto level = m_asks.find(price);

        if (level == m_asks.end())
            return 0;

        for (const auto& order : level->second)
        {
            total += order.quantity;
        }
    }
    return total;
}

const Order* OrderBook::GetOrder(OrderId id) const
{
    auto found = m_orderIndex.find(id);
    if (found == m_orderIndex.end())
        return nullptr;
        
    return &*found->second.it;
}

template <typename OppositeBook>
void OrderBook::Match(Order& incoming, OppositeBook& opposite, std::vector<Trade>& trades)
{
    while (incoming.quantity > 0 && !opposite.empty())
    {
        Price bestPrice = opposite.begin()->first;
        bool crosses = (incoming.side == Side::Buy) ? incoming.price >= bestPrice : incoming.price <= bestPrice;
        if (!crosses)
            break;

        auto& level = opposite.begin()->second;
        Order& resting = level.front();

        Quantity fill = std::min(incoming.quantity, resting.quantity);

        OrderId buyId = (incoming.side == Side::Buy) ? incoming.id : resting.id;
        OrderId sellId = (incoming.side == Side::Sell) ? incoming.id : resting.id;

        Trade trade { buyId, sellId, resting.price, fill };
        trades.push_back(trade);

        incoming.quantity -= fill;
        resting.quantity -= fill;

        if (resting.quantity == 0)
        {
            m_orderIndex.erase(resting.id);
            level.pop_front();
        }
        
        if (level.empty())
            opposite.erase(opposite.begin());
    }
}

void OrderBook::MatchIncoming(Order& incoming, std::vector<Trade>& trades)
{
    if (incoming.side == Side::Buy)
        Match(incoming, m_asks, trades);
    else
        Match(incoming, m_bids, trades);
}