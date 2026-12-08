# Geobot Changelog
# 2.1.1
* Preserve the GBPATH file format and measurements on re-save; invalidate measured data when the replay changes.
* Add experimental practice/editor cube pathfinding and separate versioned .gbpath files with route samples and measured jump response. Add loading support and planner regression tests.
* Preserve Geometry Dash 2.2091 native Speed Changes timing; avoid repeated synthetic updates while native speed is active and delegate delta calculation to the game.
* Switch the current development package to `benno111.geobot.dev` and restore its disclosed 30-day expiration lock and notice. Stable package IDs remain exempt.
* Fix Android and iOS search keyboards remaining open when loading or selecting macros, including Select All and replacement confirmation.
* Synchronize the CMake project version with the mod manifest.

# 2.0.0
* Target Geometry Dash 2.2091 with the Geode nightly SDK.
* Temporarily suspend iOS builds until the official 2.2091 bindings provide the required hook addresses.
* Trim the mod to a macrobot
* removed the "auto save mode" toggle

# 1.1.3
* added macro favorites and a favorites filter
* removed the update popup

# 1.1.2
* moved to geode version 5.10.1

# 1.1.1
* fixed some bugs.

# 1.1.0
* remove alpha/development labels from feature flags
* fix pathfinder feature flag access

# 1.0.0
* add geode 5x and 2.208
* starting the process to fork it from xd-bot
* menu overhauls
* added blur (broken)
* add editor boting
* moving all settings in one place
* add star rate override
* add frame perfect counter
* bundling ffempeg with the mod
* harware acelreated renderer
* added the dependencies for ffempeg

