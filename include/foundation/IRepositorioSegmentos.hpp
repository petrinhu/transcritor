#pragma once

#include "foundation/erros_db.hpp"
#include "foundation/segmento_transcricao.hpp"
#include <QString>
#include <QVector>
#include <cstdint>
#include <expected>

/**
 * @class IRepositorioSegmentos
 * @brief Port de persistência de segmentos de transcrição (ID-26, ID-27).
 *
 * Responsabilidades:
 * - Salvar segmentos transcritos (ts_ms, falante_id, texto, áudio_ref)
 *   com criptografia AES-256-GCM (DEK por sessão)
 * - Carregar segmentos de uma sessão já aberta
 *
 * Implementação: GerenciadorBanco
 * Context: Foundation → emite novaTranscricao → conecta a salvarSegmento
 *
 * ISP: 4 métodos (interface segregada, não viola limite ≤5).
 */
class IRepositorioSegmentos {
public:
    virtual ~IRepositorioSegmentos() = default;

    /**
     * @brief Salva um segmento de transcrição criptografado na sessão atual.
     *
     * @param sessaoId ID da sessão (obtido via GerenciadorBanco::sessaoAtualId)
     * @param ts_ms Timestamp Unix em milissegundos
     * @param falanteId Identificador do falante (ex: "pessoa_0", "pessoa_1") — plaintext
     * @param texto Texto do segmento — criptografado com AES-256-GCM (DEK)
     * @param audioRefEnc Referência de áudio criptografada (opcional, padrão vazio para ID-26)
     * @param duracaoMs Duração REAL do PCM da janela transcrita, em ms (ID-373). Plaintext
     *                  (não é PII — mesmo tratamento da coluna `falante`). Padrão 0
     *                  (desconhecida, precedente ID-26 de backward compatibility).
     * @param overlap   Segmento cai em janela de fala sobreposta (W-M2, diarização em lote).
     *                  Plaintext (mesmo tratamento de duracaoMs/falanteId). Padrão false
     *                  (precedente ID-373 de backward compatibility — segmento legado ou
     *                  turno isolado).
     *
     * @return std::expected<void, ErroDb> (ID-118): sucesso vazio, ou erro tipado —
     *         SessaoInvalida (sessaoId <= 0), CifraFalhou (DEK não cifrou), IoFalhou (INSERT
     * falhou).
     *
     * Precondições:
     * - abrirBanco(caminho, senha) foi bem-sucedido
     * - salvarSessao(nome, nomeMedico) foi chamado antes
     * - sessaoId > 0
     *
     * Garante:
     * - Texto cifrado com AES-256-GCM usando DEK da sessão
     * - Segmento persistido em SQLite (modo WAL, crash-safe)
     * - Isolamento por sessão (segmentos de outra sessão não acessíveis)
     */
    [[nodiscard]] virtual std::expected<void, ErroDb>
    salvarSegmento(int sessaoId, int64_t ts_ms, const QString& falanteId, const QString& texto,
                   const QString& audioRefEnc = {}, int64_t duracaoMs = 0,
                   bool overlap = false) = 0;

    /**
     * @brief Carrega todos os segmentos de uma sessão, em ordem crescente de ts_ms.
     *
     * @param sessaoId ID da sessão a consultar
     * @return std::expected<QVector<SegmentoTranscricao>, ErroDb> (ID-118): no sucesso,
     *         os segmentos decifrados (vazio LEGÍTIMO = sessão sem segmentos = Ok({}),
     *         distinto de falha de leitura). Segmentos individualmente ilegíveis
     *         (DEK/BLOB corrompido) são pulados — não derrubam a carga inteira.
     *         `duracao_ms` (ID-373) vem preenchido do que foi persistido; 0 para
     *         segmentos gravados antes do ID-373 (coluna `DEFAULT 0`). `overlap` (W-M2)
     *         idem; false para segmentos gravados antes da migração additive.
     *
     * Precondições:
     * - abrirBanco(caminho, senha) foi bem-sucedido
     * - carregarSessao(sessaoId) foi chamado antes (DEK ativa)
     */
    [[nodiscard]] virtual std::expected<QVector<SegmentoTranscricao>, ErroDb>
    carregarSegmentos(int sessaoId) = 0;

    /**
     * @brief Atualiza o `falante` de um segmento já gravado (R2-T3a).
     *
     * Usado pela diarização em LOTE (pós-stop): ao vivo o segmento é gravado com
     * rótulo PROVISÓRIO (kFalantePendente, ""); quando a gravação para, o clustering
     * global atribui "pessoa_x" a cada turno e este método reescreve o falante no
     * banco. Identificação por (sessaoId, ts_ms) — o ts_ms é o timestamp Unix em ms
     * com que o segmento foi gravado (chave estável de cada SegmentoTranscricao).
     *
     * @param sessaoId  ID da sessão (sessaoId > 0).
     * @param ts_ms     Timestamp Unix em ms do segmento a atualizar (chave do UPDATE).
     * @param falanteId Novo rótulo de falante (plaintext: "pessoa_0", "pessoa_1", ...).
     *
     * @return std::expected<void, ErroDb>: sucesso vazio, ou erro tipado —
     *         SessaoInvalida (sessaoId <= 0), IoFalhou (UPDATE falhou). O `falante` é
     *         plaintext (não cifrado), então não há CifraFalhou aqui. Um UPDATE que não
     *         casa nenhuma linha NÃO é erro (idempotente: sucesso vazio) — o segmento
     *         pode ter sido descartado/não persistido (caminho de backpressure).
     *
     * Precondições:
     * - abrirBanco(caminho, senha) foi bem-sucedido
     * - sessaoId > 0
     */
    [[nodiscard]] virtual std::expected<void, ErroDb>
    atualizarFalanteSegmento(int sessaoId, int64_t ts_ms, const QString& falanteId) = 0;

    /**
     * @brief Substitui TODOS os segmentos de uma sessão pelo conjunto final (W-M2).
     *
     * Usado pela diarização em LOTE ao concluir o pós-processamento: em vez de N
     * UPDATEs pontuais (atualizarFalanteSegmento, um por segmento provisório), o
     * pipeline pode ter recomputado a segmentação inteira (bordas de turno, merge de
     * segmentos sobrepostos, `overlap` recalculado) e precisa trocar o conjunto
     * completo de uma vez.
     *
     * Transacional tudo-ou-nada: DELETE dos segmentos antigos + INSERT dos finais
     * ocorrem em uma única transação SQLite. Qualquer falha no meio faz ROLLBACK —
     * os segmentos originais permanecem intactos (nunca um estado parcial: sessão
     * sem segmento nenhum, ou com metade antiga + metade nova). `secure_delete=ON`
     * (ID-152) já zera as páginas liberadas pelo DELETE — sem VACUUM aqui (VACUUM
     * exige estar fora de transação; fica a cargo de deletarSessao/expurgo).
     *
     * @param sessaoId ID da sessão (sessaoId > 0).
     * @param finais   Conjunto completo de segmentos finais a persistir (substitui os
     *                 existentes). Cada elemento é cifrado com a DEK da sessão ativa,
     *                 mesmo caminho de salvarSegmento.
     *
     * @return std::expected<void, ErroDb>: sucesso vazio, ou erro tipado —
     *         SessaoInvalida (sessaoId <= 0), CifraFalhou (DEK não cifrou algum
     *         segmento — rollback), IoFalhou (DELETE/INSERT/commit falhou — rollback).
     *
     * Precondições:
     * - abrirBanco(caminho, senha) foi bem-sucedido
     * - carregarSessao(sessaoId) ou salvarSessao(...) foi chamado antes (DEK ativa)
     * - sessaoId > 0
     */
    [[nodiscard]] virtual std::expected<void, ErroDb>
    substituirSegmentosSessao(int sessaoId, const QVector<SegmentoTranscricao>& finais) = 0;
};
