#include "app/performance.h"

#include <windows.h>

#include <timeapi.h>

namespace wcu {

bool KeepRealtimePerformance() {
    // ControlMask con StateMask a cero: el programa renuncia al ahorro de energia y a que
    // se ignore su resolucion de reloj, tambien con la ventana oculta.
    PROCESS_POWER_THROTTLING_STATE state{};
    state.Version = PROCESS_POWER_THROTTLING_CURRENT_VERSION;
    state.ControlMask = PROCESS_POWER_THROTTLING_EXECUTION_SPEED |
                        PROCESS_POWER_THROTTLING_IGNORE_TIMER_RESOLUTION;
    state.StateMask = 0;
    const bool unthrottled = SetProcessInformation(GetCurrentProcess(), ProcessPowerThrottling,
                                                   &state, sizeof(state)) != FALSE;
    // La decodificacion espera en pasos del reloj: 1 ms en lugar de 15,6 ms. Windows lo
    // deshace solo al cerrar el programa.
    const bool fineClock = timeBeginPeriod(1) == TIMERR_NOERROR;
    return unthrottled && fineClock;
}

}  // namespace wcu
