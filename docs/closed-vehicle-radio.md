# Radio in closed vehicles

In retail, a player sitting in a tank, a helicopter or a plane hears a soldier standing outside in
person, as clearly as on foot. With this optional setting, a listener whose seat has a
`soundFilter` (`ObjectTemplate.soundFilter`, the filter the game already uses for that seat's own
radio) hears such a soldier over the radio instead: only from his own team, with the sender's
filter. Seats without a `soundFilter`, such as open jeeps and exposed gunner positions, keep retail
behaviour.

| Command | Where | Effect | Default |
|---|---|---|---|
| `gamelogic.messages.closedVehicleRadio <bool>` | `Sound/VoiceMessages_AutomaticallyTriggered.con` | Turns the setting on. | `0` |

Source: `Code/BF2/Game/Main/Game.cpp`, `Code/BF2/Game/GameLogic/VoiceMessages.cpp`. This is not
retail behaviour; an issue is to be opened before it is proposed upstream.
