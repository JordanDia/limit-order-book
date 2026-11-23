#include "ReferenceBook.hpp"
#include <limits>
#include <algorithm>

AddResult ReferenceBook::AddLimit(Side side, Price price, Quantity qty)
{
    if (qty == 0 || price <= 0)
        return { std::nullopt, {} };

    AddResult result { m_nextId, {} };

    Order order { m_nextId, side, price, qty };

    Match(order, result.trades);

    if (order.quantity > 0)
        m_orders.push_back(order);

    m_nextId++;
    return result;
}

AddResult ReferenceBook::AddMarket(Side side, Quantity qty)
{
    if (qty == 0)
        return {std::nullopt, {} };
        
    AddResult result { m_nextId, {} };
    
    Price price = (side == Side::Buy) ? std::numeric_limits<Price>::max() : std::numeric_limits<Price>::min();
    Order order { m_nextId, side, price, qty };
    
    Match(order, result.trades);

    m_nextId++;
    return result;
}

bool ReferenceBook::Cancel(OrderId id)
{
    auto removedCount = std::erase_if(m_orders, [id](const Order& order) {
        return order.id == id;
    });

    if (removedCount != 1)
        return false;
    
    return true;
}

std::optional<Price> ReferenceBook::BestBid() const
{
    Price highestPrice = std::numeric_limits<Price>::min();
    bool found = false;

    for (const auto& order : m_orders)
    {
        if (order.side != Side::Buy)
            continue;
        
        highestPrice = std::max(order.price, highestPrice);
        found = true;
    }

    if (found)
        return highestPrice;
    
    return std::nullopt;
}

std::optional<Price> ReferenceBook::BestAsk() const
{
    Price lowestPrice = std::numeric_limits<Price>::max();
    bool found = false;

    for (const auto& order : m_orders)
    {
        if (order.side != Side::Sell)
            continue;
        
        lowestPrice = std::min(order.price, lowestPrice);
        found = true;
    }

    if (found)
        return lowestPrice;
    
    return std::nullopt;
}

Quantity ReferenceBook::VolumeAt(Side side, Price price) const
{
    Quantity result = 0;

    for (const auto& order : m_orders)
    {
        if (order.side != side || order.price != price)
            continue;

        result += order.quantity;
    }

    return result;
}

const Order* ReferenceBook::GetOrder(OrderId id) const
{
    auto it = std::find_if(m_orders.begin(), m_orders.end(), [id](const Order& order) {
        return order.id == id;
    });

    if (it == m_orders.end())
        return nullptr;

    return &*it;
}

void ReferenceBook::Match(Order& incoming, std::vector<Trade>& trades)
{
    while (incoming.quantity > 0)
    {
        auto targetPrice = (incoming.side == Side::Buy) ? BestAsk() : BestBid();

        if (!targetPrice.has_value())
            break;
        
        bool crosses = (incoming.side == Side::Buy) ? incoming.price >= targetPrice : incoming.price <= targetPrice;
        if (!crosses)
            break;

        

        auto restingIt = std::find_if(m_orders.begin(), m_orders.end(), [&incoming, targetPrice](const Order& o)
        {
            return o.price == targetPrice && o.side != incoming.side;
        });

        Order& resting = *restingIt;

        Quantity fill = std::min(incoming.quantity, resting.quantity);

        OrderId buyId = (incoming.side == Side::Buy) ? incoming.id : resting.id;
        OrderId sellId = (incoming.side == Side::Sell) ? incoming.id : resting.id;

        trades.emplace_back( buyId, sellId, resting.price, fill );

        incoming.quantity -= fill;
        resting.quantity -= fill;

        if (resting.quantity <= 0)
        {
            m_orders.erase(restingIt);
        }
    }
    
}
