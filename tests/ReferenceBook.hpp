#pragma once
#include <orderbook/OrderBook.hpp>

class ReferenceBook
{
public:
    AddResult AddLimit(Side side, Price price, Quantity qty);
    AddResult AddMarket(Side side, Quantity qty);
    bool Cancel(OrderId id);

    std::optional<Price> BestBid() const;
    std::optional<Price> BestAsk() const;
    Quantity VolumeAt(Side side, Price price) const;
    const Order* GetOrder(OrderId id) const;

private:
    void Match(Order& incoming, std::vector<Trade>& trades);

private:
    OrderId m_nextId = 1;
    std::vector<Order> m_orders;
};

