/* spec_antro_leviatano.hpp
 * Procedure speciali per l'Antro del Leviatano (zona 85, aree/antro_leviatano).
 * - leviathan_vortex : il Leviatano crea un vortice che disperde i pg nel mare sommerso,
 *                      e a volte soffia acqua bollente o gelida.
 * - NaturalistTeacher: Aelthuil insegna la spell "air bubble" e gestisce il suo negozio.
 * - LeviathanScale   : lo scudo-scaglia, chi lo imbraccia resiste al vortice e
 *                      dimezza i danni del Leviatano.
 * - HighPriestSoul   : l'anima che custodisce la scaglia.
 */
#ifndef SPEC_ANTRO_LEVIATANO_HPP
#define SPEC_ANTRO_LEVIATANO_HPP

#include "typedefs.hpp"

namespace Alarmud {

GENERICSPECIAL_FUNC(leviathan_vortex);
GENERICSPECIAL_FUNC(NaturalistTeacher);
GENERICSPECIAL_FUNC(LeviathanScale);
GENERICSPECIAL_FUNC(HighPriestSoul);
/** true se victim imbraccia la scaglia e attacker e' il Leviatano: danno dimezzato. */
[[nodiscard]] bool leviathan_scale_absorbs(const struct char_data* attacker, const struct char_data* victim);

} // namespace Alarmud

#endif /* SPEC_ANTRO_LEVIATANO_HPP */
