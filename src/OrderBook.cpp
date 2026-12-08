#include "orderbook/OrderBook.hpp"
#include <algorithm>
#include <limits>
#include <stdexcept>

OrderBook::OrderBook(Price minPrice, Price maxPrice, std::size_t expectedOrders)
    : m_minPrice(minPrice), m_maxPrice(maxPrice)
{

    if (minPrice >= maxPrice)
        throw std::invalid_argument("minPrice must be below maxPrice");

    m_bids.resize(maxPrice - minPrice + 1);
    m_asks.resize(maxPrice - minPrice + 1);

    m_orders.reserve(expectedOrders);
    m_orderIndex.reserve(expectedOrders);
}

AddResult OrderBook::AddLimit(Side side, Price price, Quantity qty)
{
    if (qty == 0 || price < m_minPrice || price > m_maxPrice)
        return { std::nullopt, {} };

    AddResult result { m_nextId, {} };
    Order order { m_nextId, side, price, qty };
    MatchIncoming(order, result.trades);

    if (order.quantity > 0)
    {
        Slot slot = Allocate(order);
        std::size_t index = static_cast<std::size_t>(price - m_minPrice);
        auto& book = (side == Side::Buy) ? m_bids : m_asks;
        Level& level = book[index];

        if (side == Side::Buy)
        {
            m_restingBids++;
            if (m_bids[m_bestBidIndex].head == NIL || index > m_bestBidIndex)
                m_bestBidIndex = index;
        }  
        else
        {
            m_restingAsks++;
            if (m_asks[m_bestAskIndex].head == NIL || index < m_bestAskIndex)
                m_bestAskIndex = index;
        }

        PushBack(level, slot);

        OrderLocation loc {};
        loc.side = side;
        loc.level = static_cast<std::uint32_t>(index);
        loc.slot = slot;

        m_orderIndex[m_nextId] = loc;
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
    auto& book = (loc.side == Side::Buy) ? m_bids : m_asks;
    auto index = loc.level;

    auto& level = book[index];

    Slot slot = loc.slot;
    Unlink(level, slot);
    Free(slot);

    if (loc.side == Side::Buy)
        m_restingBids--;
    else
        m_restingAsks--;

    if (level.head == NIL)
    {
        if (loc.side == Side::Buy && index == m_bestBidIndex && m_restingBids != 0)
            UpdateBestBid();
        else if (loc.side == Side::Sell && index == m_bestAskIndex && m_restingAsks != 0)
            UpdateBestAsk();
    }

    m_orderIndex.erase(found);
    return true;
}

std::optional<Price> OrderBook::BestBid() const
{
    if (m_restingBids != 0)
        return static_cast<Price>(m_bestBidIndex + m_minPrice);

    return std::nullopt;
}

std::optional<Price> OrderBook::BestAsk() const
{
    if (m_restingAsks != 0)
        return static_cast<Price>(m_bestAskIndex + m_minPrice);

    return std::nullopt;
}

Quantity OrderBook::VolumeAt(Side side, Price price) const
{
    if (price < m_minPrice || price > m_maxPrice)
        return 0;

    Quantity total = 0;
    Slot curr = NIL;
    std::size_t index = static_cast<std::size_t>(price - m_minPrice);

    auto& book = (side == Side::Buy) ? m_bids : m_asks;
    const auto& level = book[index];
    curr = level.head;

    while (curr != NIL)
    {
        total += m_orders[curr].order.quantity;
        curr = m_orders[curr].next;
    }
    
    return total;
}

const Order* OrderBook::GetOrder(OrderId id) const
{
    auto found = m_orderIndex.find(id);
    if (found == m_orderIndex.end())
        return nullptr;
        
    return &(m_orders[found->second.slot].order);
}

void OrderBook::Match(Order& incoming, std::vector<Level>& opposite, std::vector<Trade>& trades)
{
    while (incoming.quantity > 0)
    {
        std::size_t bestOppositeIndex = (incoming.side == Side::Buy) ? m_bestAskIndex : m_bestBidIndex;

        if (opposite[bestOppositeIndex].head == NIL)
            break;

        auto& level = opposite[bestOppositeIndex];

        Price bestPrice = bestOppositeIndex + m_minPrice;
        bool crosses = (incoming.side == Side::Buy) ? incoming.price >= bestPrice : incoming.price <= bestPrice;
        if (!crosses)
            break;
        
        Order& resting = m_orders[level.head].order;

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

            Slot slot = level.head;
            Unlink(level, slot);
            Free(slot);

            if (incoming.side == Side::Buy)
                m_restingAsks--;
            else
                m_restingBids--;
        }
        
        if (level.head == NIL)
        {
            if (incoming.side == Side::Buy && m_restingAsks != 0)
                UpdateBestAsk();
            else if (incoming.side == Side::Sell && m_restingBids != 0)
                UpdateBestBid();
        }
    }
}

void OrderBook::MatchIncoming(Order& incoming, std::vector<Trade>& trades)
{
    if (incoming.side == Side::Buy)
        Match(incoming, m_asks, trades);
    else
        Match(incoming, m_bids, trades);
}

Slot OrderBook::Allocate(const Order& order)
{
    Slot s = static_cast<Slot>(m_orders.size());
    if (m_freeHead != NIL)
    {
        s = m_freeHead;
        m_freeHead = m_orders[m_freeHead].next;

        m_orders[s].order = order;
        m_orders[s].prev = NIL;
        m_orders[s].next = NIL;
    }
    else
    {
        m_orders.push_back({ order, NIL, NIL });
    }
    
    return s;
}

void OrderBook::Free(Slot s)
{
    m_orders[s].next = m_freeHead;
    m_freeHead = s;
}

void OrderBook::PushBack(Level& level, Slot s)
{
    if (level.head == NIL)
    {
        level.head = s;
        level.tail = s;
    }
    else
    {
        m_orders[level.tail].next = s;
        m_orders[s].prev = level.tail;
        level.tail = s;
    }
}

void OrderBook::Unlink(Level& level, Slot s)
{
    if (m_orders[s].prev == NIL && m_orders[s].next == NIL)
    {
        level.head = NIL;
        level.tail = NIL;
    }
    else if (m_orders[s].next == NIL)
    {
        level.tail = m_orders[s].prev;
        m_orders[level.tail].next = NIL;
    }
    else if (m_orders[s].prev == NIL)
    {
        level.head = m_orders[s].next;
        m_orders[level.head].prev = NIL;
    }
    else
    {
        OrderNode& prevNode = m_orders[m_orders[s].prev];
        OrderNode& nextNode = m_orders[m_orders[s].next];

        prevNode.next = m_orders[s].next;
        nextNode.prev = m_orders[s].prev;
    }
}

void OrderBook::UpdateBestBid()
{
    for (std::size_t i = m_bestBidIndex; i-- > 0; )
    {
        if (m_bids[i].head != NIL)
        {
            m_bestBidIndex = i;
            break;
        }
    }
}

void OrderBook::UpdateBestAsk()
{
    for (std::size_t i = m_bestAskIndex + 1; i < m_asks.size(); i++)
    {
        if (m_asks[i].head != NIL)
        {
            m_bestAskIndex = i;
            break;
        }
    }
}
