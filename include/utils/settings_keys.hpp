#pragma once

/**
 * @brief Chaves QSettings centralizadas — fonte única da verdade.
 *
 * Uso: QSettings s; s.value(SK::kAiModeloPadrao, "base")
 */
namespace SK {

// Doctor
inline constexpr const char* kDoctorNomeMedico = "doctor/nome_medico";

// Diarização — seleção de motor em runtime (ID-142).
//   "pyannote" = orquestrador pyannote+CAM++ (SegmentadorPyannote + GerenciadorEmbeddings);
//   "ecapa" (valor legado, migrado para "pyannote" no boot) / qualquer outro = modo legado
//            (somente GerenciadorEmbeddings, sem segmentador).
inline constexpr const char* kDiarizacaoMotor = "diarizacao/motor";

// Diarização: número máximo de falantes simultâneos (BUG 3 / ajuste rápido pré-gravação).
// Fonte única da verdade do controle replicado em duas telas (PainelConfiguracoes e
// JanelaPrincipal, ao lado do botão Gravar). Faixa válida 1..9 (kDiarizacaoMaxFalantesMax),
// default 2 (kDiarizacaoMaxFalantesDefault). Ambos os controles leem/gravam esta chave.
// Estas constantes também são lidas pelo backend de diarização (consumidor planejado):
// kDiarizacaoMaxFalantesMax é o teto de falantes; kDiarizacaoMaxFalantesDefault, o valor
// inicial sem chave gravada.
inline constexpr const char* kDiarizacaoMaxFalantes = "diarizacao/max_falantes";
inline constexpr int kDiarizacaoMaxFalantesMin = 1;
inline constexpr int kDiarizacaoMaxFalantesMax = 9;
inline constexpr int kDiarizacaoMaxFalantesDefault = 2;

// Diarização: numero fixo de falantes para o algoritmo de diarização (ID-351).
// Composto por: 1 medico (fixo) + 1 paciente (fixo) + 0..2 acompanhantes (configuravel).
// Faixa valida: 2..4; default 2 (medico + paciente, sem acompanhantes).
// Lido por MotorDiarizacao::inicializar() a cada nova sessao.
inline constexpr const char* kDiarizacaoNFalantes = "diarizacao/n_falantes";
inline constexpr int kDiarizacaoNFalantesMin = 2;
inline constexpr int kDiarizacaoNFalantesMax = 4;
inline constexpr int kDiarizacaoNFalantesDefault = 2;

// Geral
inline constexpr const char* kGeralExibirWizard = "geral/exibir_wizard_ao_iniciar";

// Geral — setup inicial concluído (wizard OBRIGATÓRIO no primeiro uso).
// Semântica: ausente/false (default) = setup NUNCA concluído => wizard obrigatório
// (Cancelar desabilitado, Esc e fechar janela bloqueados). Gravado true por
// SetupWizard::salvarPreferencia() ao aceitar (Finish). Uma vez true, cancelar é
// permitido e o app abre normalmente.
inline constexpr const char* kGeralSetupConcluido = "geral/setup_concluido";

// Audio
inline constexpr const char* kAudioDispositivoPadrao = "audio/dispositivo_padrao";

// AI / Modelos  (canônico: "ai/modelo_padrao" — painel_configuracoes usava "ai/modelo"
// incorretamente)
inline constexpr const char* kAiModeloPadrao = "ai/modelo_padrao";
// kAiModeloEcapa ("ai/modelo_ecapa") removida — chave morta (só era gravada, nunca lida).
// O artefato de diarização é rastreado pelo GerenciadorModelos via id "diarizacao".
inline constexpr const char* kAiEngine = "ai/engine"; // default: "whisper"

// AI / Especialidade médica (ID-42): seleciona o initial prompt contextual do
// GerenciadorPrompts aplicado ao motor STT (melhora precisão do vocabulário).
// Default "geral" (Especialidade::Geral). Valores aceitos (case-insensitive):
// "geral", "cardiologia", "neurologia", "psiquiatria", "ortopedia", "pediatria",
// "cirurgia", "ginecologia", "dermatologia", "oftalmologia". Valor desconhecido =>
// fallback "geral" (fail-safe: prompt genérico em vez de nenhum).
inline constexpr const char* kEspecialidadeMedica = "ai/especialidade";

// Sessão
inline constexpr const char* kSessaoUltimaDescricao = "sessao/ultima_descricao";
inline constexpr const char* kSessaoUltimaId = "sessao/ultima_id";

// UI / Export
inline constexpr const char* kUiTipoPastaSaida = "ui/tipo_pasta_saida";
inline constexpr const char* kUiPastaSaida = "ui/pasta_saida";

// LGPD — aviso de export (ID-171): export = dado médico em claro; regex != desidentificação.
// Valor "nao_mostrar" suprime o diálogo; ausente/qualquer outro => exibir aviso (fail-secure).
inline constexpr const char* kExportAvisoLgpd = "lgpd/export_aviso";

// LGPD — aviso ao copiar para o clipboard (ID-89): o texto da sessão pode conter dados
// médicos confidenciais e o clipboard é um canal de vazamento (histórico do gerenciador,
// colagem em sistemas externos). Mesma semântica do export: valor "nao_mostrar" suprime o
// diálogo; ausente/qualquer outro => exibir aviso (fail-secure, só suprime com opt-out consciente).
inline constexpr const char* kClipboardAvisoLgpd = "lgpd/clipboard_aviso";

// LGPD — retenção automática de dados (ID-47): expurgo de sessões antigas.
// Semântica: 0 (default) = SEM retenção automática; N > 0 = apagar sessões com
// data > N dias na abertura do banco. Minimização de dados (LGPD art. 16): dado
// médico não deve persistir além do necessário. O expurgo reusa deletarSessao
// (secure_delete + VACUUM + wal_checkpoint) — wipe criptográfico real, não DELETE lógico.
inline constexpr const char* kRetencaoDias = "lgpd/retencao_dias";

// Backup emergência (ID-144)
inline constexpr const char* kBackupChave = "backup/chave_enc";

// Backup emergência — profundidade de recuperação (ID-46): nº de arquivos de
// backup cifrados mantidos em rotação (slots _0.._N-1; _0 = mais recente).
// Default 3. Clampado a >= 1 em realizarBackupEmergencia() (fail-safe contra
// valor 0/negativo que desativaria a recuperação silenciosamente).
inline constexpr int kNumBackupSessoesDefault = 3;
inline constexpr const char* kNumBackupSessoes = "autosave/num_backups";

// Auto-save incremental (ID-45): intervalo do timer de auto-save em ms.
// Default 30000 (30s). Mínimo efetivo 10000 (10s) — clampado em iniciarGravacao().
// Valores abaixo do mínimo são rejeitados (fail-safe contra I/O excessivo no
// banco cifrado por timer mal configurado).
inline constexpr int kAutoSaveIntervalDefaultMs = 30000;
inline constexpr int kAutoSaveIntervalMinMs = 10000;
inline constexpr const char* kAutoSaveIntervalMs = "autosave/intervalo_ms";

// Doctor — nome cifrado (ID-148); fallback plaintext: kDoctorNomeMedico
inline constexpr const char* kDoctorNomeMedicoEnc = "doctor/nome_medico_enc";

// LGPD — dado biométrico (voice fingerprint do médico): retenção + revogação (ID-226).
//
// O embedding de voz do médico (CAM++ 192-dim) é dado biométrico (LGPD art. 5º, II — categoria
// sensível, art. 11). Exige base legal, MINIMIZAÇÃO e prazo de retenção DECLARADO
// (art. 5º, II; art. 16, I), além de exclusão acionável pelo titular (art. 18, VI).
//
// kEmbeddingRetencaoDias — prazo de retenção do template biométrico, em dias.
//   Semântica: 0 (default seguro) = SEM expiração automática (mantém enquanto o app
//   estiver instalado e o médico cadastrado); N > 0 = template considerado EXPIRADO
//   quando (agora - data_criacao) > N dias. Default 0 evita apagar silenciosamente o
//   perfil vocal — a expiração é uma escolha explícita do titular, não um efeito surpresa.
inline constexpr const char* kEmbeddingRetencaoDias = "lgpd/embedding_retencao_dias";

// kEmbeddingDataCriacao — carimbo ISO-8601 (Qt::ISODate) de quando o template foi
//   gravado. É o relógio de referência da retenção. Ausente/vazio => sem data
//   registrada => embeddingExpirado() devolve false (fail-secure: não expira o que não
//   tem origem conhecida). Gravado em salvarEmbeddingMedico(); removido em revogar.
//   NÃO é PII por si só (apenas um timestamp), por isso pode ficar em QSettings.
inline constexpr const char* kEmbeddingDataCriacao = "lgpd/embedding_data_criacao";

// kEmbeddingPathLegado — path NÃO-canônico onde uma versão antiga gravou o template
//   biométrico via salvarEmbeddingMedico(path, cripto) (ID-271). Existe apenas durante
//   a migração: salvarEmbeddingMedico(cripto) detecta esta chave, move o arquivo cifrado
//   para o path canônico (caminhoEmbeddingMedico()) com read-after-write, apaga o legado
//   e remove a própria chave. Após a migração a chave nunca mais é gravada. NÃO é PII
//   (apenas um caminho de arquivo), por isso pode ficar em QSettings.
inline constexpr const char* kEmbeddingPathLegado = "lgpd/embedding_path_legado";

// Sidecar Python (whisperX+pyannote, W-M2 pivô híbrido): comando de invocação do
// processo de análise pós-sessão. Resolução em AnalisadorSidecar::comandoResolvido():
// env TRANSCRITOR_SIDECAR_CMD (override de teste/dev) > esta chave QSettings >
// indisponível (disponivel()==false). Produção (caminho canônico do venv/binário
// empacotado) fica para a fase de empacotamento — deferido, não faz parte de W-M2.
inline constexpr const char* kSidecarComando = "sidecar/comando";

// Sidecar Python — diretórios dos modelos locais consumidos pelo modo "diarize"
// (contrato.py §0.2: modelos.{whisper_dir,align_dir,pyannote_dir}, obrigatórios).
// Lidos em Foundation::pararSessao (BLOCO 3) ao montar ParamsAnalise. Default vazio:
// quem POPULA de fato é a fase de download/empacotamento (W-M4, R1 deferido) — o
// caminho real do sidecar só roda pós-W-M4; até lá o modo "diarize" falha com
// ParamsInvalidos (contrato do sidecar), tratado como qualquer outro ErroSidecar.
inline constexpr const char* kSidecarWhisperDir = "sidecar/whisper_dir";
inline constexpr const char* kSidecarAlignDir = "sidecar/align_dir";
inline constexpr const char* kSidecarPyannoteDir = "sidecar/pyannote_dir";

// RepositorioPerfilVoz (W-M3/T3, decisão Q-B=B1): repositório NOVO e dedicado
// do perfil de voz do médico (perfil_voz_medico.enc), separado do template
// legado de GerenciadorEmbeddings (embedding_medico.enc). kPerfilVozDataCriacao
// é a âncora de retenção deste arquivo NOVO — não colide com kEmbeddingDataCriacao
// (legado). A POLÍTICA de retenção (nº de dias) é compartilhada via
// kEmbeddingRetencaoDias (uma só regra de negócio no app, duas âncoras de data
// porque são dois arquivos/formatos distintos).
inline constexpr const char* kPerfilVozDataCriacao = "perfil_voz/data_criacao";

// Sentinela de falante nao-identificado (embedding vazio ou extracao falhou).
// Usado pelo pipeline de diarizacao e pela UI de lista de falantes. Nao conta
// para o teto de pacientes (tratado como slot especial, nao como pessoa real).
inline constexpr const char* kFalanteDesconhecido = "Desconhecido";

} // namespace SK
