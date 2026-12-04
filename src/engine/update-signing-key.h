#pragma once

namespace kai::engine {

// Chave PÚBLICA ed25519 (base64, 32 bytes) que verifica o SHA256SUMS.sig das releases. A privada é o secret
// UPDATE_SIGNING_KEY do environment "release" no GitHub e uma cópia do dono fora dele. Trocar a chave faz as versões
// já instaladas recusarem a próxima release (docs/updates.md).
inline constexpr char kUpdateSigningPublicKey[] = "95MNdtfAHTu5QaLneTYrcNDNcwWU8ZbycPTTqU/aYv0=";

} // namespace kai::engine
