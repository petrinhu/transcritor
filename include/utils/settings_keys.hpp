#pragma once

/**
 * @brief Chaves QSettings centralizadas — fonte única da verdade.
 *
 * Uso: QSettings s; s.value(SK::kAiModeloPadrao, "base")
 */
namespace SK {

// Doctor
inline constexpr const char* kDoctorNomeMedico        = "doctor/nome_medico";

// Geral
inline constexpr const char* kGeralExibirWizard        = "geral/exibir_wizard_ao_iniciar";

// Audio
inline constexpr const char* kAudioDispositivoPadrao   = "audio/dispositivo_padrao";

// AI / Modelos  (canônico: "ai/modelo_padrao" — painel_configuracoes usava "ai/modelo" incorretamente)
inline constexpr const char* kAiModeloPadrao           = "ai/modelo_padrao";
inline constexpr const char* kAiModeloEcapa            = "ai/modelo_ecapa";
inline constexpr const char* kAiEngine                 = "ai/engine";  // default: "whisper"

// Sessão
inline constexpr const char* kSessaoUltimaDescricao    = "sessao/ultima_descricao";
inline constexpr const char* kSessaoUltimaId           = "sessao/ultima_id";

// UI / Export
inline constexpr const char* kUiTipoPastaSaida         = "ui/tipo_pasta_saida";
inline constexpr const char* kUiPastaSaida             = "ui/pasta_saida";

// LGPD — aviso de export (ID-171): export = dado médico em claro; regex != desidentificação.
// Valor "nao_mostrar" suprime o diálogo; ausente/qualquer outro => exibir aviso (fail-secure).
inline constexpr const char* kExportAvisoLgpd          = "lgpd/export_aviso";

// Backup emergência (ID-144)
inline constexpr const char* kBackupChave              = "backup/chave_enc";

// Doctor — nome cifrado (ID-148); fallback plaintext: kDoctorNomeMedico
inline constexpr const char* kDoctorNomeMedicoEnc      = "doctor/nome_medico_enc";

} // namespace SK
