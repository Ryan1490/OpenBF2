# Film tap

`[CHOSEN, not recovered]` A picture cannot show that something stands still which ought to move. This makes a film of what the
game draws, at a steady 60 pictures a second, for those who test it. It needs no window in front and no desktop: a recorder of the
screen sees nothing of a game that runs on a desktop of its own.

It is off, and costs nothing, unless the environment has `OPENBF2_FILM`: the name of a file. Every tenth picture the renderer looks
whether that file is there. It has one line, and is deleted as soon as it has been read:

    <pipe> <wide> <high> <pictures a second> <seconds>

The renderer opens that named pipe (`\\.\pipe\...`) and writes the pictures to it, `wide * high * 4` bytes each, blue, green, red and
one that means nothing. `ffmpeg -f rawvideo -pix_fmt bgr0 -s <wide>x<high> -r <rate> -i <pipe>` makes a film of them.

- The pictures are those that go to the screen, pages and interface included (`rendererPresent`, before `Present`).
- Their rate is that of the film, whatever that of the game: one that comes late stands for all that have become due.
- They are read back three pictures later, so the game does not wait for the graphics card.
- A film ends before its time when nobody reads it, when the reader is 120 pictures behind, or when the device is lost.

`Code/BF2/RendDX9/FilmTap.cpp`. The Direct3D 12 renderer goes through the same place. Windows only.
