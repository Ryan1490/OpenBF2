// [CHOSEN, not recovered] Retail fix: Crossing zero preserves the destruction event.
#pragma once
namespace dice { namespace hfe { namespace world { namespace crossing {
// A destroyed object is in its wreck states from 0 HP on. Rounding up to whole percents would keep
// a large wreck in state 0, and its -1 group waiting, until it had lost the first percent.
inline int damageState(float hitPoints,int percent)
{
    return hitPoints<=0 && percent>-1 ? -1 : percent;
}
template<class Table>
typename Table::mapped_type missingZero(const Table& levels,float from,float to,
                                       typename Table::mapped_type selected)
{
    if (!selected || !(from>0 && to<=0)) return nullptr;
    auto zero=levels.find(0);
    return zero!=levels.end() && zero->second!=selected ? zero->second : nullptr;
}
// Retry only a failed template, never the successful siblings in the same group.
template<class Factory>
auto create(Factory factory) -> decltype(factory())
{
    auto* effect=factory();
    return effect ? effect : factory();
}
} } } }
