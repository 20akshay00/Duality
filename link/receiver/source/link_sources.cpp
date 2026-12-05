// The engine's DSi link code (duality/platform/nds/remote/), compiled into dlrun. Included here
// rather than listed in the Makefile: BlocksDS's Makefile names an object after its source's
// path, so a source at ../../ would put its object outside build/.

#include "duality/platform/nds/exit_in_interrupt.cpp"
#include "duality/platform/nds/remote/link_server.cpp"
#include "duality/platform/nds/remote/resident_loader.cpp"
#include "duality/platform/nds/remote/rom_receiver.cpp"
#include "duality/platform/nds/remote/socket_io.cpp"
#include "duality/platform/nds/remote/watch_queue.cpp"
