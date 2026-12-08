# geobot
<cl>geobot</c> is a focused macro and click bot designed to be easy to use, mainly for <cg>showcases</c>.

# Development builds
The development package is identified as `benno111.geobot.dev`. It expires 30 days after its build date, shows an expiry notice, and blocks Geobot recording and playback on launch after expiry. Geometry Dash itself is not closed and saved macros are not deleted. Disable the stable Geobot package before enabling the development build to avoid overlapping hooks.

# Experimental Pathfinding
Enable Pathfinding in the Macro settings and restart a practice attempt or local editor playtest from the start. The planner tests short forward trajectories around static cube obstacles and uses native player inputs. Platformer exploration currently moves right only. Dual, non-cube, inverted/sideways gravity and custom TPS are unsupported. Dynamic triggers, slopes (approximated by rectangles), and precision timing may cause failures. Each attempt saves a versioned .gbpath JSON file in the macro folder. The normal Load Macro list can replay its inputs. Suspected fake jumps are no-observed-response flags, not proof of dispensability; no inputs are automatically deleted. Disable the mode for manual play. Rewards remain disabled on assisted attempts.

GBPATH files retain their dedicated extension and measurements when re-saved without changing the route. Editing the input sequence invalidates the original measurements; edited files remain GBPATH but are explicitly marked unmeasured.

# Features
* Macro recording and playback.
* Macro save/load system.
* Always-on macro autosaving, including editor playtesting.
* Accuracy modes (Vanilla / Input Fixes / Frame Fixes).
* Frame Offset and Frame Fix Limit controls.
* Lock Delta and Auto Stop Playing controls.
* Basic Clickbot.
* Practice Fixes.

# How to Use
* Open the menu with the `Open Menu` keybind or the pause-menu button.
* Enable `Record` to start recording.
* Play the level/practice run.
* Enable `Play` to run the recorded macro.
* Adjust macro behavior in the menu settings list (no need to edit JSON settings).

# Thanks
* Zilko for creating the backend.