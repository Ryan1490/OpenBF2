# What a man has done in this round

**Status: [CHOSEN, not recovered].** The leader of a squad and the commander can look at the sheet of one of their men: what he has done in the round that is on, with
what, how he is now, and his last two minutes. The original game has the list of the scores alone.

## Who sees whose

| | Himself | The leader of his squad | The commander of his side | Anybody else, an enemy |
|---|---|---|---|---|
| The sheet | yes | yes | yes | no |

The server decides, and asks again with each sheet that it sends: who changes his squad or his side, or loses his rank, gets no more of them. One sheet at a time goes to
one player, once a second, as long as his page asks for it. Bots have sheets like people.

## Where

- On the page of the [squad](squads.md), the button *Sheet* beside the name of the man that the leader has chosen. It is folded until then.
- On the page of the [commander](commander.md), beside [the picture out of his eyes](cameras.md), in the place of the assets; one press brings those back.

## What it tells

- **This round**: points, kills, deaths, assists, vehicles, flags, help, hits on his own side, each beside the average of his side (the upright mark). What nobody does on a
  map has no line.
- **Right now**: health, stamina, what is in his weapons and how much of it is left; under fire, when somebody has hit him in the last seconds.
- **His weapons**: shots, how many of them hit, kills, how far away.
- **His last two minutes**: whom he has killed and with what, wounds, help, flags, where he came in.

Nothing in it tells more of an enemy than what the chat tells everybody: who was killed.

## Where the numbers come from

The server counts them from what the engine does, and from no script: a mod with scripts of its own changes nothing here, and the points alone are those of the list of the
scores. A hit and a kill are taken where the armour takes the damage (`combat::took`), help where the engine gives points for it, a flag when it changes sides while he stands
at it, shots from the counter that the engine keeps for each weapon anyway. An assist is somebody else's kill of whom he had taken twenty hit points in the same life.
Everything begins anew with a round.

## For a mod

It takes `openbf2.squads.records`, [a line of the mod](mod-functions.md); without it nothing is counted, and no page offers it. Blocks and colours as on every [page](pages.md); the texts begin with
`record.`.

## Between a server and the clients

Two data blocks, sent to clients alone that have answered ours ([kits](kits.md)): `RECS`, a sheet as text, one thing a line; `RECA`, "look 12" from a client, which asks again
every two seconds. A client writes only to a server that has sent an empty sheet first, so nothing of it goes to a server of EA.

## Code

`Game/Records/Record` counts and writes without the engine (`Code/Tests/match_record.cpp`), `RecordEngine` ties it to the match, the network and the rights. The page is
`Menu/Modern/ModernMenuRecord` with `pages/record.rml`.
