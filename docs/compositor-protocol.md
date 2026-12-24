# Compositor control protocol

The shell steers `elios-compositor` through a Unix socket, `$XDG_RUNTIME_DIR/elios-$WAYLAND_DISPLAY.sock`.
Children find its path in `ELIOS_SOCKET`. Only the session's user can open it. Any number of clients may connect.

Commands are lines of words. Events are lines of JSON, sent to every client. A command that is unknown or
fails is answered with `{"event":"error"}`; success is silent.

| Command | Effect |
|---|---|
| `home` | show the home screen |
| `show ID`, `close ID`, `kill ID` | bring an app to the front; ask it to close; end it |
| `action NAME` | act like a gesture: `home`, `overview`, `back`, `notifications`, `control-center` |
| `rotate normal\|90\|180\|270` | turn the picture |
| `blank on\|off` | black screen; the touch that wakes it does nothing else. Ends when the client that asked for it goes away |
| `awake on\|off` | no `idle` while on. Ends when the client goes away. Apps use the Wayland idle-inhibit protocol instead |
| `lock`, `unlock PIN` | lock if a PIN is set, else `error`; check the PIN |
| `idle SECONDS` | send `idle` after this long without input; 0 for never |
| `gesture OPTION VALUE` | `edge-size` 4 to 60, `commit-distance` 20 to 300, `hold-ms` 100 to 1500, or an edge and its action |
| `stats` | answer with frames drawn since the last `stats`, and the time spent on them |

| Event | Meaning |
|---|---|
| `{"event":"apps","active":ID,"apps":[...]}` | the open apps, most recent first: `id`, `pid`, `app_id`, `title`, `thumbnail` (a PPM file). Active 0 is the home screen. Sent on connecting and on every change |
| `action`, value NAME | a gesture the shell has to act on. `dismiss`: a touch beside an open panel |
| `key`, value NAME | a button on the case: `power`, `volume-up`, ... |
| `typing`, value `on` or `off` | a text field has the focus: show or hide the keyboard. `on` comes again after a tap in the app with that field |
| `locked`, value `on` or `off` | sent on every change, and on connecting if locked |
| `unlock`, value `wrong`, `wait SECONDS` or `failed` | the PIN was refused |
| `idle`, `wake` | no input for the set time; input again |
| `stats` | `frames`, `ms` (total), `max_ms` |

Sandboxed apps get neither this socket nor the normal Wayland one, but `elios-$WAYLAND_DISPLAY.guests`
(`ELIOS_GUEST_DISPLAY`), a Wayland socket that hides every protocol not listed in `compositor/guests.c`.

With `ELIOS_TEST=1` the compositor also takes `touch down|move|up ...` and `key NAME`, for the tests. Never set
it in an image: any program of the user could then act as the user's finger.
