#pragma once

#include "foundation/erros_sidecar.hpp"
#include "foundation/secure_memory.hpp"
#include <QString>
#include <cstdint>
#include <expected>
#include <vector>

/**
 * @file wav_writer.hpp
 * @brief Cabeçalho WAV (RIFF/PCM) compartilhado + utilitários de escrita.
 *
 * Camada: Backend. Extraído de leitor_escritor_arquivos.cpp (DRY — onda W-M2
 * Lane B) para ser reusado tanto pelo caminho legado plaintext/debug
 * (`LeitorEscritorArquivos::salvarAudio`, [[deprecated]] — ID-149) quanto pelo
 * WAV temporário do sidecar Python (`escreverWavTemporario`), que alimenta o
 * pipeline whisperX/pyannote no STOP sem jamais deixar PCM de voz — dado
 * médico, LGPD — em disco com permissões abertas.
 */

/**
 * @struct WavHeader
 * @brief Cabeçalho RIFF/WAVE PCM de 44 bytes, gravado byte-a-byte via `sizeof`.
 *
 * ⚠️ SENTINELA — NÃO REORDENAR OS CAMPOS. `escreverWavInt16` grava este struct
 * inteiro via `file.write(reinterpret_cast<const char*>(&header),
 * sizeof(WavHeader))`. `sizeof(WavHeader)` e o offset de cada campo dependem
 * estritamente desta ORDEM DE DECLARAÇÃO (sem padding surpresa: todos os
 * campos já estão alinhados por tamanho decrescente/natural). Reordenar
 * (inclusive trocar o tipo de um campo por um de tamanho diferente) desloca
 * todos os campos seguintes e corrompe o WAV SILENCIOSAMENTE — sem erro de
 * compilação, sem crash; o arquivo vira lixo binário que alguns decoders
 * ainda "aceitam" com áudio errado.
 */
struct WavHeader {
    char riff[4] = {'R', 'I', 'F', 'F'};
    uint32_t fileSize = 0;
    char wave[4] = {'W', 'A', 'V', 'E'};
    char fmt[4] = {'f', 'm', 't', ' '};
    uint32_t fmtSize = 16;
    uint16_t audioFormat = 1; // PCM
    uint16_t numChannels = 0;
    uint32_t sampleRate = 0;
    uint32_t byteRate = 0;
    uint16_t blockAlign = 0;
    uint16_t bitsPerSample = 0;
    char data[4] = {'d', 'a', 't', 'a'};
    uint32_t dataSize = 0;
};

/**
 * @brief Escreve um WAV PCM int16 mono a partir de amostras float (clamp ±1.0).
 *
 * Uso: caminho plaintext/debug (`LeitorEscritorArquivos::salvarAudio`,
 * [[deprecated]]). NÃO usar para dado médico — sem controle de permissão nem
 * zeroing pós-uso; ver `escreverWavTemporario` para o caminho seguro (LGPD).
 *
 * ⚠️ Desvio da assinatura combinada (void → bool): sem sinal de retorno, uma
 * falha de `QFile::open`/escrita ficaria muda para o chamador — contradiz
 * "erro com contexto, nunca engolido" (ambos os consumidores, `salvarAudio` e
 * `escreverWavTemporario`, precisam propagar essa falha). Reportado ao
 * integrador da onda para ratificação.
 *
 * @return false se a abertura ou a escrita falharem (causa logada via
 *         qWarning); true após gravar header + N amostras convertidas.
 */
[[nodiscard]] bool escreverWavInt16(const QString& caminho, const std::vector<float>& amostras,
                                    int taxaAmostragem);

/**
 * @brief Escreve um WAV PCM int16 temporário para consumo do sidecar Python (LGPD).
 *
 * Contrato de segurança (dado médico — PCM de voz):
 * - Diretório `$XDG_RUNTIME_DIR/transcritor/` (tmpfs por-usuário; cai para
 *   `QDir::tempPath()` com `qWarning` se a variável não existir), permissão
 *   0700 (dono lista/atravessa, mais ninguém).
 * - Arquivo com nome imprevisível (`QUuid::createUuid`), permissão 0600
 *   setada ANTES do payload — nenhuma janela em que o arquivo exista com as
 *   permissões herdadas do umask do processo.
 * - `amostras` é `SecureVec<float>` (ZeroingAllocator, foundation/secure_memory.hpp)
 *   — NUNCA copiado para um `std::vector` comum antes da escrita (perderia a
 *   garantia de zeroing na próxima realocação do buffer do chamador); a
 *   escrita lê diretamente do buffer seguro.
 *
 * O chamador é responsável por invocar `apagarWavComZeroing` assim que o
 * sidecar terminar de consumir o arquivo (contrato do pipeline STOP →
 * sidecar; ver lane do parser de saída do sidecar).
 *
 * @return caminho absoluto do WAV criado, ou
 *         `unexpected(ErroSidecar::WavInvalido)` se dir/arquivo não puderam
 *         ser criados ou a escrita falhou (causa logada via qWarning).
 */
[[nodiscard]] std::expected<QString, ErroSidecar>
escreverWavTemporario(const SecureVec<float>& amostras, int taxaAmostragem);

/**
 * @brief Sobrescreve o conteúdo de `caminho` com zeros, preservando o tamanho.
 *
 * Passo de `apagarWavComZeroing` extraído em função própria para ser
 * unit-testável de forma determinística (sem depender de vencer a corrida
 * entre a escrita e o `unlink`, que uma execução síncrona single-thread não
 * expõe). Abre `QIODevice::ReadWrite` — NUNCA `WriteOnly`, que truncaria o
 * arquivo e liberaria os blocos antigos em vez de zerá-los in-place.
 *
 * @return true se o arquivo (existente) foi sobrescrito com sucesso, ou se
 *         `caminho` não existe (NOOP); false se a abertura/escrita falhou
 *         (causa logada via qWarning).
 */
[[nodiscard]] bool zerarConteudoArquivo(const QString& caminho);

/**
 * @brief Apaga um WAV temporário sobrescrevendo o conteúdo com zeros antes do unlink.
 *
 * LGPD — expurgo seguro (espelha `PRAGMA secure_delete` do SQLite, ID-152):
 * `QFile::remove` sozinho apenas desvincula o inode; os blocos físicos
 * (tmpfs ou disco) continuam legíveis até realocação. Chama
 * `zerarConteudoArquivo` e então remove (best-effort: mesmo se o zeroing
 * falhar, tenta remover — perder o arquivo silenciosamente seria pior que
 * removê-lo sem zerar).
 *
 * Idempotente: caminho inexistente é NOOP silencioso (sem qWarning/erro) —
 * chamar duas vezes (ex.: cleanup em `finally` + cleanup de erro) é seguro.
 */
void apagarWavComZeroing(const QString& caminho);
