#pragma once

/**
 * @file audio_constants.hpp
 * @brief Constantes de audio compartilhadas por todas as camadas do pipeline.
 *
 * Fonte unica da verdade para parametros de audio que sao replicados em
 * multiplos modulos (taxa de amostragem do pipeline 16 kHz mono). Nao tem
 * dependencias de Qt nem de terceiros -- includivel por qualquer camada.
 */
namespace audio {

/// Taxa de amostragem do pipeline de transcricao medica (16 kHz mono).
/// Requerida por Whisper, sherpa-onnx, ECAPA-TDNN e todos os adaptadores de audio.
inline constexpr int kSampleRate = 16000;

} // namespace audio
