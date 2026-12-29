# Compositor control protocol

The shell steers `elios-compositor` through a Unix socket, `$XDG_RUNTIME_DIR/elios-$WAYLAND_DISPLAY.sock`.
Children find its path in `ELIOS_SOCKET`. Only the session's user can open it. Any number of clients may connect.

A client may hang up right after its last command: it is still carried out. Bytes in an app's name that are not UTF-8 arrive as `?`.

Commands are lines of words. Events are lines of JSON, sent to every client. A command that is unknown or
fails is answered with `{"event":"error"}`; success is silent.

| Command | Effect |
|---|---|
| `home` | show the home screen |
| `show ID`, `close ID`, `kill ID` | bring an app to the front; ask it to close; end it |
| `beside ID` | show an app on the right of the one on screen (or of the last one used); upright, below it. The two come and go together, and a full-screen app has only its own part, until the divider between them is pushed to an edge, or one is closed |
| `alone ID` | show an app without the one that shared the screen with it |
| `divider RRGGBB RRGGBB` | the colors of the space between two apps and of the handle in it |
| `action NAME` | act like a gesture: `home`, `overview`, `back`, `notifications`, `control-center` |
| `rotate normal\|90\|180\|270` | turn the picture |
| `blank on\|off` | black screen; the touch that wakes it does nothing else. Ends when the client that asked for it goes away |
| `awake on\|off` | no `idle` while on. Ends when the client goes away. Apps use the Wayland idle-inhibit protocol instead |
| `lock`, `unlock PIN` | lock if a PIN is set, else `error`; check the PIN |
| `cover`, `open` | as `lock`, but without a PIN the screen is locked all the same, and `open` opens it; `error` if there is a PIN |
| `lift POINTS` | the lock screen follows a finger up this far, 0 lets it fall back; `error` if `open` would not open it. When it opens it slides up the rest of the way, and `locked off` comes when it is gone |
| `idle SECONDS` | send `idle` after this long without input; 0 for never |
| `gesture OPTION VALUE` | `edge-size` 4 to 60, `commit-distance` 20 to 300, `hold-ms` 100 to 1500, or an edge and its action |
| `layout LAYOUT VARIANT OPTIONS` | the real keyboards' layout, in XKB's names; `-` for no variant |
| `words on\|off` | send this client `words` whenever the text before the cursor changes. Off when it goes away |
| `complete START WORD` | put WORD and a space in place of START, if START still stands before the cursor |
| `stats` | answer with frames drawn since the last `stats`, and the time spent on them |

| Event | Meaning |
|---|---|
| `{"event":"apps","active":ID,"beside":ID,"apps":[...]}` | the open apps, most recent first: `id`, `pid`, `app_id`, `title`, `thumbnail` (a PPM file). Active 0 is the home screen; `beside` is the app that shares the screen with it, or 0. Sent on connecting and on every change |
| `action`, value NAME | a gesture the shell has to act on. `dismiss`: a touch beside an open panel |
| `key`, value NAME | a button on the case: `power`, `volume-up`, ... |
| `typing`, value `on` or `off` | a text field has the focus: show or hide the keyboard. `on` comes again after a tap in the app with that field |
| `keyboard`, value `on` or `off` | a real keyboard is there or gone; the on-screen one makes room. Sent on connecting if there is one |
| `text`, value TEXT | typed on a real keyboard while no app was there to take it: on the home screen it begins a search. Also Enter (`\r`), Backspace (`\b`), Escape and the space |
| `words` | only after `words on`: `before` (the text before the cursor), `open`, `inside`, `cut`, and the field's `hint` and `purpose` |
| `locked`, value `on`, `swipe` (no PIN: `open` is enough) or `off` | sent on every change, and on connecting if locked |
| `unlock`, value `wrong`, `wait SECONDS` or `failed` | the PIN was refused |
| `idle`, `wake` | no input for the set time; input again |
| `stats` | `frames`, `ms` (total), `max_ms`; `started`: seconds from the kernel's start to the shell's first picture |

Sandboxed apps get neither this socket nor the normal Wayland one, but `elios-$WAYLAND_DISPLAY.guests`
(`ELIOS_GUEST_DISPLAY`), a Wayland socket that hides every protocol not listed in `compositor/guests.c`.

With `ELIOS_TEST=1` the compositor also takes `touch down|move|up ...`, `key NAME` and `keyboard on|off|CODE 0|1` (a pretend real keyboard), for the tests. Never set
it in an image: any program of the user could then act as the user's finger.
