// [CHOSEN, not recovered] Retail fix: Crossing zero preserves the destruction event.
#pragma once
namespace dice { namespace hfe { namespace world { namespace crossing {
template<class Table>
typename Table::mapped_type missingZero(const Table& levels,float from,float to,
                                       typename Table::mapped_type selected)
{
    if (!selected || !(from>0 && to<0)) return nullptr;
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
