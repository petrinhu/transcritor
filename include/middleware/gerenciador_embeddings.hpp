#pragma once

#include "foundation/IAudioFrame.hpp"
#include "foundation/ICriptografia.hpp"
#include <QString>
#include <expected>
#include <memory>
#include <vector>

/**
 * @class GerenciadorEmbeddings
 * @brief Gerencia embeddings de speakers para diarização
 *
 * Camada: Middleware
 * Responsabilidade: Extrair e comparar embeddings de áudio
 */
class GerenciadorEmbeddings {
public:
    GerenciadorEmbeddings();
    // ID-175: destrutor definido no .cpp — zera (OPENSSL_cleanse) todos os embeddings
    // biométricos (médico + falantes) antes de liberar o heap (LGPD art. 11).
    // ID-139: também precisa estar no .cpp por causa do unique_ptr<Impl> (tipo incompleto).
    ~GerenciadorEmbeddings();

    // ─── ID-139: extração real de embedding via CAM++ ONNX ────────────────────

    /**
     * @brief Carrega o modelo de embedding de voz (CAM++ 192-dim, ONNX) para extração real.
     *
     * Inspeciona os nomes de tensor reais do grafo (GetInputNameAllocated /
     * GetOutputNameAllocated) e a shape do output para auto-detectar a dimensão
     * do embedding (192 para CAM++ de produção, 512 para variantes). Idempotente.
     *
     * Não-fatal: se o arquivo não existir ou o carregamento falhar, o objeto
     * permanece em MODO STUB (extrairEmbedding devolve 512 zeros), preservando
     * o contrato dos testes de ID-164 que rodam sem modelo presente.
     *
     * @param caminhoModelo path absoluto do .onnx (ex.: .../models/diarizacao.onnx).
     * @return true se a sessão ONNX foi criada; false se ficou em modo stub.
     */
    [[nodiscard]] bool inicializarONNX(const QString& caminhoModelo);

    /// @return true se uma sessão ONNX real está carregada (não-stub).
    [[nodiscard]] bool onnxCarregado() const noexcept;

    // Embeddings
    /**
     * @brief Extrai o embedding de voz do áudio bruto (16 kHz mono PCM).
     *
     * MODO STUB (sem modelo): devolve std::vector<float>(512, 0.0f) — contrato
     *   herdado de ID-164. MODO ONNX: log-mel fbank Kaldi (pocketfft, 80 bins, hop 160,
     *   frame 400) → inferência CAM++ → embedding L2-normalizado (192-dim para o modelo
     *   de produção). Os buffers temporários de mel/áudio são zerados (OPENSSL_cleanse)
     *   por serem dado biométrico (LGPD art. 11).
     */
    [[nodiscard]] std::vector<float> extrairEmbedding(const std::vector<float>& audio) const;

    /**
     * @brief Sobrecarga que lê o PCM direto do quadro de áudio (ADR-0004).
     *
     * Usa frame.pcm (SecureVec, já zeroado no dtor). Ignora frame.sampleRate ≠ 16k:
     * a reamostragem é responsabilidade do normalizador a montante (igual a
     * SegmentadorPyannote::segmentar).
     */
    [[nodiscard]] std::vector<float> extrairEmbedding(const IAudioFrame& frame) const;

    [[nodiscard]] float similaridade(const std::vector<float>& a,
                                     const std::vector<float>& b) const;

    /**
     * @brief (F3/ID-288) Computa o featurizer fbank Kaldi 80-dim TIME-MAJOR + CMN global.
     *
     * EXPOSTO PARA PARIDADE DE FEATURIZER (teste de gate de CI). O front-end real vive
     * em Impl::computarFbank (PIMPL, privado); este método é o ÚNICO ponto de acesso
     * controlado para o teste de paridade numérica (tests/test_embeddings_fbank.cpp)
     * bater contra o gabarito gerado por kaldi-native-fbank (cos_sim > 0.9999), SEM
     * exigir o modelo ONNX. Não é porta/interface (ISP não se aplica a classe concreta
     * de middleware); adicionar 1 método de teste documentado é aceitável e mantém a
     * interface pública limpa, evitando expor o PIMPL.
     *
     * @param pcm   sinal PCM mono 16 kHz, float32 em [-1, 1].
     * @param tOut  [out] número de frames T produzidos.
     * @return features [T, 80] TIME-MAJOR (frame externo, mel bin interno), já com CMN
     *         global mean-only aplicado. Vazio se o sinal não rende nenhum frame.
     */
    [[nodiscard]] std::vector<float> computarFbankParaTeste(const std::vector<float>& pcm,
                                                            int& tOut) const;

    // ID-146: cripto obrigatório — dado biométrico não é salvo/lido em plaintext.
    // ID-226: salvar também carimba a data de criação (SK::kEmbeddingDataCriacao),
    // âncora do prazo de retenção LGPD (art. 16, I).
    //
    // ID-271: overload SEM path — usa caminhoEmbeddingMedico() (mesmo path canônico
    // que revogarEmbeddingMedico() consome), eliminando a divergência de caminho
    // entre salvar e revogar. É a forma CANÔNICA de persistir o template; faz também
    // a migração read-after-write de um eventual template em path legado divergente
    // (SK::kEmbeddingPathLegado) para o canônico.
    [[nodiscard]] std::expected<void, QString> salvarEmbeddingMedico(ICriptografia* cripto);

    // ID-271: versão com path explícito DEPRECIADA — o path divergente é justamente a
    // fonte do bug (salvar num lugar, revogar noutro). Mantida só para compatibilidade
    // de call sites antigos; novos chamadores devem usar o overload sem path.
    [[deprecated("Use salvarEmbeddingMedico(cripto) — ID-271")]]
    void salvarEmbeddingMedico(const QString& caminho, ICriptografia* cripto);
    bool carregarEmbeddingMedico(const QString& caminho, ICriptografia* cripto);
    void adicionarFalante(const QString& nome, const std::vector<float>& embedding);
    void limparFalantes();

    // ─── ID-226: retenção + revogação do template biométrico (LGPD art. 11/16/18) ──

    /**
     * @brief Indica se o template biométrico ultrapassou o prazo de retenção.
     *
     * Lê SK::kEmbeddingDataCriacao (ISO-8601) e SK::kEmbeddingRetencaoDias do QSettings.
     *  - Sem data de criação registrada  → false (fail-secure: não expira origem desconhecida).
     *  - kEmbeddingRetencaoDias <= 0      → false (retenção ilimitada, default seguro).
     *  - (agora - data_criacao) > N dias  → true  (template caducado, deve ser revogado).
     *
     * Consulta pura (não muta estado nem o disco) — apenas reporta a política vigente.
     */
    [[nodiscard]] bool embeddingExpirado() const;

    /**
     * @brief Revoga (apaga) o template biométrico do médico — direito do titular
     *        (LGPD art. 18, VI: eliminação de dado pessoal tratado com consentimento).
     *
     * Acionável pelo titular do dado (o médico). A operação:
     *   1. Zera embeddingMedico_ em RAM com OPENSSL_cleanse (ID-175) — sem rastro em heap/swap.
     *   2. Remove o arquivo cifrado do template em QStandardPaths::AppConfigLocation.
     *   3. Remove SK::kEmbeddingDataCriacao do QSettings (sem âncora de retenção órfã).
     *
     * Idempotente e fail-secure: se o arquivo nunca existiu, a revogação ainda
     * SUCEDE (o invariante é "template não sobrevive"); só retorna unexpected quando
     * um arquivo existente NÃO pôde ser removido (I/O), pois aí o dado persistiria.
     *
     * @return Ok(void) em sucesso; unexpected(motivo) se a remoção de I/O falhou.
     */
    [[nodiscard]] std::expected<void, QString> revogarEmbeddingMedico();

private:
    struct SpeakerData {
        QString nome;
        std::vector<float> embedding;
    };
    std::vector<SpeakerData> falantes_;
    std::vector<float> embeddingMedico_;

    // ID-139: estado ONNX (sessão, FFT pocketfft, filtros mel, nomes de tensor).
    // PIMPL mantém ONNX/FFT fora do header público (DIP/encapsulamento).
    struct Impl;
    std::unique_ptr<Impl> pimpl_;
};
