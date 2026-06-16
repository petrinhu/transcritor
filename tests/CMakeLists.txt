cmake_minimum_required(VERSION 3.20)
project(transcritor_tests LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)

find_package(Qt6 REQUIRED COMPONENTS Core Test Widgets Multimedia Sql Network DBus WaylandClient)

include_directories(
    ${CMAKE_SOURCE_DIR}/include
    ${CMAKE_SOURCE_DIR}/include/app
    ${CMAKE_SOURCE_DIR}/include/backend
    ${CMAKE_SOURCE_DIR}/include/middleware
    ${CMAKE_SOURCE_DIR}/include/frontend
    ${CMAKE_SOURCE_DIR}/include/utils
    ${CMAKE_SOURCE_DIR}/include/foundation
    ${CMAKE_SOURCE_DIR}/third_party/pocketfft
    ${whisper_SOURCE_DIR}
)

# ─── Helpers de definição de executável de teste ──────────────────────────────
function(add_test_exec target_name source_file)
    add_executable(${target_name} ${source_file})
    target_link_libraries(${target_name} PRIVATE transcritor_core Qt6::Test)
    add_test(NAME ${target_name} COMMAND ${target_name})
    # ID-252: força plataforma offscreen em TODOS os testes — evita que QtTest
    # abra janelas/dispare backend de áudio real (pipewire) durante o ctest, o que
    # podia travar o construtor de CapturadorAudio e estourar o WatchDog (SIGABRT).
    set_tests_properties(${target_name} PROPERTIES
        ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
endfunction()

# ─── Suite de Testes ─────────────────────────────────────────────────────────

# Teste de Aceitação (ATDD) — requer hardware de áudio
add_test_exec(tests_acceptance test_acceptance.cpp)

# Utils: Criptografia AES-256-GCM e Logger
add_test_exec(tests_utils test_utils.cpp)

# Middleware: SupressorRuido — RNNoise denoise in-place @16kHz (ID-163)
add_test_exec(tests_supressor_ruido test_supressor_ruido.cpp)

# Middleware: GerenciadorDicionario — CRUD de termos, dedup, case-handling (W4 ID-200)
add_test_exec(tests_gerenciador_dicionario test_gerenciador_dicionario.cpp)

# Middleware: GerenciadorPrompts — prompts contextuais por especialidade (W4 ID-204)
add_test_exec(tests_gerenciador_prompts test_gerenciador_prompts.cpp)

# Middleware: SanitizadorMedico, ProcessadorComandos, MascaradorPII (ex-AnonimizadorLGPD, ID-224)
add_test_exec(tests_middleware test_middleware.cpp)

# Middleware: InjetorTexto — FakeInput/clipboard (ID-40)
add_test_exec(tests_injetor_texto test_injetor_texto.cpp)

# Middleware: HotSwapModel — troca de engine STT em runtime (ID-166)
add_test_exec(tests_hot_swap_model test_hot_swap_model.cpp)

# Utils: Logger — anonimização LGPD + bug setFileName (ID-151)
add_test_exec(tests_logger test_logger.cpp)

# Backend: resolvedor de chave-mestra — migração QSettings→keystore (ID-169)
add_test_exec(tests_armazenamento_seguro test_armazenamento_seguro.cpp)

# Backend: GerenciadorModelos e ModelChecksum
add_test_exec(tests_backend test_backend.cpp)

# CapturadorAudio: QAudioSource, hotplug, lista dispositivos (ID-11)
add_test_exec(tests_capturador_audio test_capturador_audio.cpp)

# Frontend: SetupWizard, ListaFalantes
add_test_exec(tests_frontend test_frontend.cpp)

# ProcessadorVAD — detecção de voz (matemática pura, sem hardware)
add_test_exec(tests_vad test_processador_vad.cpp)
# Middleware: VadSilero — VAD neural ONNX com fallback RMS (W6 ID-141)
add_test_exec(tests_vad_silero test_vad_silero.cpp)
# Middleware: VadSileroWhisper — VAD Silero NATIVO do whisper.cpp + seleção/fallback (ID-323 F2)
add_test_exec(tests_vad_silero_whisper test_vad_silero_whisper.cpp)

# Diarização viva — MotorDiarizacaoPyannoteCpp (overflow/gestão nominal) + GerenciadorEmbeddings + DiarizacaoAsync
add_test_exec(tests_diarizacao test_motor_diarizacao.cpp)

# MotorWhisper — contrato de estado sem modelo carregado
add_test_exec(tests_whisper test_motor_whisper.cpp)

# Formatadores de saída: Markdown, SRT e JSON
add_test_exec(tests_formatadores test_formatador_markdown.cpp)

# FormatadorTXT: resolução de alias e fallback (ID-28)
add_test_exec(tests_formatador_txt test_formatador_txt.cpp)

# FormatadorPDF: HTML header, escape de título, segmentos vazios (ID-203, ID-241)
add_test_exec(tests_formatador_pdf test_formatador_pdf.cpp)

# FormatadorSRT: segmento básico + injection (W4 ID-240)
add_test_exec(tests_formatador_srt test_formatador_srt.cpp)

# FormatadorJSON: validade JSON + escape de caracteres (W4 ID-240)
add_test_exec(tests_formatador_json test_formatador_json.cpp)

# Infra: CMake config, deps, capabilities de build (ID 01)
add_test_exec(tests_infra test_infra.cpp)
target_link_libraries(tests_infra PRIVATE Qt6::WaylandClient)

# GerenciadorBanco: PBKDF2 KEK/DEK, WAL mode, IRepositorioSessao (ID 07)
add_test_exec(tests_banco test_banco.cpp)

# SegmentoTranscricao: data model central Foundation (ID 15)
add_test_exec(tests_segmento test_segmento_transcricao.cpp)

# AliasMap: falante_id -> display_name persistido no SQLite criptografado (ID 16)
add_test_exec(tests_alias_map test_alias_map.cpp)

# Sessao: persistência completa de segmentos + nome médico + AliasMap (ID 26)
add_test_exec(tests_sessao test_sessao.cpp)

# DoctorLock Wiring: calibracaoConcluida → Foundation → registrarMedico (ID 18, 19)
add_test_exec(tests_doctor_lock_wiring test_doctor_lock_wiring.cpp)

# KDF: IDerivadorChave port + DerivadorArgon2id adapter (ID-90)
add_test_exec(tests_kdf test_kdf.cpp)

# WhisperContextPool: pool RAII de contextos Whisper (ID-110)
add_test_exec(tests_whisper_context_pool test_whisper_context_pool.cpp)

# AliasMapLRUCache: cache LRU 20-slot write-through com zeroing LGPD (ID-114)
add_test_exec(tests_alias_map_lru_cache test_alias_map_lru_cache.cpp)

# Foundation: carregarSessao + setRepositorioSegmentos + setAliasCache + sessaoCarregada (ID-29)
add_test_exec(tests_foundation test_foundation.cpp)

# ListaFalantes: falanteId/displayName, rename inline, delegate (ID-28-29)
add_test_exec(tests_lista_falantes test_lista_falantes.cpp)

# ReconciliadorFalantes: redirect reversível de merge em runtime (ID-293c)
add_test_exec(tests_reconciliador_falantes test_reconciliador_falantes.cpp)

# PoliticaModeloGpu + DialogoModeloGpu: gate de ajuste GPU pré-gravação (ID-306)
add_test_exec(tests_politica_modelo_gpu test_politica_modelo_gpu.cpp)
target_link_libraries(tests_politica_modelo_gpu PRIVATE Qt6::Widgets)

# EngineRegistry: adapter concreto de IEngineFactory + TDD/ATDD (ID-130)
add_test_exec(tests_engine_registry test_engine_registry.cpp)

# RecomendadorModelo + PerfilEngine: pipeline de escolha de modelo GPU-first,
# overhead proporcional, 4 estados. Genérico p/ distribuição (faixas de VRAM/RAM,
# sem GPU). Fase A — ID-312/313/314/315.
add_test_exec(tests_recomendador_modelo test_recomendador_modelo.cpp)

# SeletorEngine: seleção de engine STT por vendor de GPU (R1.4) — lógica pura.
# NVIDIA→whisper-sherpa (se compilado), AMD/Intel/CPU→whisper; respeita override.
add_test_exec(tests_seletor_engine test_seletor_engine.cpp)

# AppBootstrap: composition root extraído do ctor de JanelaPrincipal (W5 ID-185 Fase 1)
add_test_exec(tests_app_bootstrap test_app_bootstrap.cpp)

# ControladorExport: lógica de exportação extraída de JanelaPrincipal (W5 ID-185 Fase 2)
add_test_exec(tests_controlador_export test_controlador_export.cpp)

# MotorFasterWhisper: CTranslate2 adapter + mel spectrogram (pocketfft) (ID-131)
add_executable(tests_faster_whisper test_faster_whisper.cpp)
target_link_libraries(tests_faster_whisper PRIVATE transcritor_core Qt6::Test Qt6::Concurrent)
add_test(NAME tests_faster_whisper COMMAND tests_faster_whisper)

# MotorSherpaWhisper: adapter sherpa-onnx (Whisper large-v3 ONNX CUDA) (R1.3).
# HAS_SHERPA_ONNX é propagado transitivamente pelo transcritor_core (alvo PUBLIC
# sherpa_onnx::cxx). O decode real é gated por HAS_SHERPA_ONNX + presença do modelo
# em disco (QSKIP se ausente — não baixa 1.7 GB). Aplica o rpath/LD_LIBRARY_PATH do
# sherpa para que o decode real ache as .so CUDA (igual ao sherpa_smoke).
add_executable(tests_sherpa_whisper test_sherpa_whisper.cpp)
target_link_libraries(tests_sherpa_whisper PRIVATE transcritor_core Qt6::Test Qt6::Concurrent)
add_test(NAME tests_sherpa_whisper COMMAND tests_sherpa_whisper)
if(WITH_SHERPA_ONNX)
    sherpa_onnx_apply_rpath(tests_sherpa_whisper)
    set_tests_properties(tests_sherpa_whisper PROPERTIES
        ENVIRONMENT "QT_QPA_PLATFORM=offscreen;LD_LIBRARY_PATH=${SHERPA_ONNX_RUNTIME_LIB_DIR}:$ENV{LD_LIBRARY_PATH}")
else()
    set_tests_properties(tests_sherpa_whisper PROPERTIES
        ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
endif()

# MotorDiarizacaoSherpa: adapter de diarização em LOTE via sherpa OfflineSpeakerDiarization
# (R2-T2). HAS_SHERPA_ONNX é propagado transitivamente pelo transcritor_core. O decode real
# é gated por HAS_SHERPA_ONNX + presença dos 2 modelos ONNX em disco + fixture WAV (QSKIP se
# ausentes — não baixa nada). Aplica o rpath/LD_LIBRARY_PATH do sherpa p/ achar as .so CUDA.
add_executable(tests_diarizacao_sherpa test_diarizacao_sherpa.cpp)
target_link_libraries(tests_diarizacao_sherpa PRIVATE transcritor_core Qt6::Test)
add_test(NAME tests_diarizacao_sherpa COMMAND tests_diarizacao_sherpa)
if(WITH_SHERPA_ONNX)
    sherpa_onnx_apply_rpath(tests_diarizacao_sherpa)
    set_tests_properties(tests_diarizacao_sherpa PROPERTIES
        ENVIRONMENT "QT_QPA_PLATFORM=offscreen;LD_LIBRARY_PATH=${SHERPA_ONNX_RUNTIME_LIB_DIR}:$ENV{LD_LIBRARY_PATH}")
else()
    set_tests_properties(tests_diarizacao_sherpa PROPERTIES
        ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
endif()

# SegmentadorPyannote: pyannote/segmentation-3.0 ONNX + log-mel (pocketfft) (ID-138)
# FFT vem do transcritor_core (pocketfft vendored); sem dependência externa de FFT.
add_test_exec(tests_segmentador_pyannote test_segmentador_pyannote.cpp)

# GerenciadorEmbeddings: paridade do featurizer fbank Kaldi vs gabarito (F3/ID-288)
add_test_exec(tests_embeddings_fbank test_embeddings_fbank.cpp)

# ThemeManager + recursos Qt: regressão do QSS embarcado em static lib que não
# carregava (faltava Q_INIT_RESOURCE no main.cpp) — tema preso no dark do KDE.
add_test_exec(tests_theme_recursos test_theme_recursos.cpp)
target_link_libraries(tests_theme_recursos PRIVATE Qt6::Widgets)

enable_testing()
