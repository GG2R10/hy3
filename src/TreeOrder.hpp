#pragma once

// The order of the windows in each workspace's tree, for bars and the like:
// `hyprctl hy3order` answers with it, and an `hy3order` event says it changed.

void initTreeOrder();
void exitTreeOrder();

// Call when a tree may have changed. Cheap: the order is compared later, once
// for all the calls made while handling one event.
void treeOrderChanged();
