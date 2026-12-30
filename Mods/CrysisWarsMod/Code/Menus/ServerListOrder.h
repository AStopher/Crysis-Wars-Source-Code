#pragma once

enum ESortColumn
{
  eSC_none,
  eSC_name,
  eSC_ping,
  eSC_players,
  eSC_map,
  eSC_mode,
  eSC_private,
  eSC_favorite,
  eSC_official,
  eSC_anticheat,
};

enum ESortType
{
  eST_ascending,
  eST_descending
};

namespace cry::lobby
{
  struct ServerListOrder
  {
    ESortColumn column;
    ESortType direction;

    bool operator()(const auto& a, const auto& b) const
    {
      // Reverse operands so equivalent rows stay equivalent in either direction.
      const auto& left = direction == eST_ascending ? a : b;
      const auto& right = direction == eST_ascending ? b : a;
      switch (column)
      {
      case eSC_name:
        if (left.m_hostName.empty() != right.m_hostName.empty())
          return !left.m_hostName.empty();
        if (left.m_hostName.empty())
          return left.m_publicIP < right.m_publicIP;
        return left.m_hostName < right.m_hostName;
      case eSC_ping:      return left.m_ping < right.m_ping;
      case eSC_players:   return left.m_numPlayers < right.m_numPlayers;
      case eSC_map:       return left.m_mapName < right.m_mapName;
      case eSC_mode:      return left.m_gameType < right.m_gameType;
      case eSC_private:   return left.m_private > right.m_private;
      case eSC_favorite:  return left.m_favorite > right.m_favorite;
      case eSC_official:  return left.m_official > right.m_official;
      case eSC_anticheat: return left.m_anticheat > right.m_anticheat;
      default:            return false;
      }
    }
  };
}
