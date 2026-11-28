#define MESHBOT_FORCE_MAINTENANCE 1
#include "../firmware/GatewayMode.h"
#include <cassert>
int main(){assert(meshbotSaveMode(true));meshbotModeBoot();assert(!meshbotGatewayMode());char b[150]{};meshbotRequestMode(true,b);assert(strstr(b,"Recovery build"));assert(!meshbotModeChanging());assert(nvs["mode"][0]==0);puts("forced maintenance boot and persistent reset passed (host mocks)");}
