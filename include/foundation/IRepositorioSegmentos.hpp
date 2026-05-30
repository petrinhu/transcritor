#pragma once

#include <QString>
#include <QVector>
#include <cstdint>
#include <expected>
#include "foundation/segmento_transcricao.hpp"
#include "foundation/erros_db.hpp"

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
 * ISP: 2 métodos (interface segregada, não viola limite ≤5).
 */
class IRepositorioSegmentos {
public:
    virtual ~IRepositorioSegmentos() = default;

    /**
     * @brief Salva um segmento de transcrição criptografado na sessão atual.
     *
     * @param sessaoId ID da sessão (obtido via GerenciadorBanco::sessaoAtualId)
     * @param ts_ms Timestamp Unix em milissegundos
     * @param falanteId Identificador do falante (ex: "MEDICO", "PACIENTE_1") — plaintext
     * @param texto Texto do segmento — criptografado com AES-256-GCM (DEK)
     * @param audioRefEnc Referência de áudio criptografada (opcional, padrão vazio para ID-26)
     *
     * @return std::expected<void, ErroDb> (ID-118): sucesso vazio, ou erro tipado —
     *         SessaoInvalida (sessaoId <= 0), CifraFalhou (DEK não cifrou), IoFalhou (INSERT falhou).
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
        salvarSegmento(int sessaoId, int64_t ts_ms,
                       const QString& falanteId,
                       const QString& texto,
                       const QString& audioRefEnc = {}) = 0;

    /**
     * @brief Carrega todos os segmentos de uma sessão, em ordem crescente de ts_ms.
     *
     * @param sessaoId ID da sessão a consultar
     * @return std::expected<QVector<SegmentoTranscricao>, ErroDb> (ID-118): no sucesso,
     *         os segmentos decifrados (vazio LEGÍTIMO = sessão sem segmentos = Ok({}),
     *         distinto de falha de leitura). Segmentos individualmente ilegíveis
     *         (DEK/BLOB corrompido) são pulados — não derrubam a carga inteira.
     *
     * Precondições:
     * - abrirBanco(caminho, senha) foi bem-sucedido
     * - carregarSessao(sessaoId) foi chamado antes (DEK ativa)
     */
    [[nodiscard]] virtual std::expected<QVector<SegmentoTranscricao>, ErroDb>
        carregarSegmentos(int sessaoId) = 0;

};

