#include "orderbook/OrderBook.hpp"
#include <algorithm>
#include <limits>


OrderBook::OrderBook(std::size_t expectedOrders)
{
    m_orders.reserve(expectedOrders);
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
        Slot slot = Allocate(order);
        if (side == Side::Buy)
        {
            auto [levelIt, inserted] = m_bids.try_emplace(price);
            auto& level = levelIt->second;

            PushBack(level, slot);

            OrderLocation loc {};
            loc.side = side;
            loc.bidLevel = levelIt;
            loc.slot = slot;

            m_orderIndex[m_nextId] = loc;
        }
        else
        {
            auto [levelIt, inserted] = m_asks.try_emplace(price);
            auto& level = levelIt->second;

            PushBack(level, slot);

            OrderLocation loc {};
            loc.side = side;
            loc.askLevel = levelIt;
            loc.slot = slot;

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

        Slot slot = loc.slot;
        Unlink(level, slot);
        Free(slot);

        if (level.head == NIL)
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
    Slot curr = NIL;
    if (side == Side::Buy)
    {
        auto levelIt = m_bids.find(price);
        if (levelIt == m_bids.end())
            return 0;

        curr = levelIt->second.head;
    }
    else
    {
        auto levelIt = m_asks.find(price);
        if (levelIt == m_asks.end())
            return 0;

        curr = levelIt->second.head;
    }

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
        }
        
        if (level.head == NIL)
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
