#pragma once

#include "foundation/ICriptografia.hpp"
#include "foundation/IDerivadorChave.hpp"
#include "foundation/IRepositorioAliasMap.hpp"
#include "foundation/IRepositorioSegmentos.hpp"
#include "foundation/IRepositorioSessao.hpp"
#include "foundation/erros_db.hpp"
#include <QByteArray>
#include <QMap>
#include <QObject>
#include <QString>
#include <QStringList>
#include <QVector>
#include <cstdint>
#include <expected>
#include <memory>

class QSqlDatabase; // fwd decl: usado por referência em inserirSegmentoCifrado (W-M2) — evita
                    // arrastar <QtSql/QSqlDatabase> (e o driver SQLite) para este header público.

// ID-157: membros guardados por INTERFACE (ICriptografia / IDerivadorChave) para
// que este header público NÃO arraste OpenSSL transitivamente. As implementações
// concretas (Criptografia, DerivadorArgon2id) são criadas no .cpp via make_unique,
// onde os headers concretos (e o OpenSSL) ficam confinados.

/**
 * @struct AuditEntry
 * @brief Entrada de leitura do audit log (ID-34) — trilha de conformidade LGPD.
 *
 * Tipo valor puro (sem QObject) para transporte da consulta listarAuditLog() à UI.
 * IMPORTANTE: NÃO carrega PII. `detalhes` contém apenas metadados (IDs, contadores,
 * políticas) — nunca nome de paciente, título de sessão nem texto de transcrição.
 * @c sessaoId == -1 sinaliza operação não atrelada a uma sessão (ex.: BANCO_CRIADO).
 */
struct AuditEntry {
    QString timestamp; ///< datetime('now','localtime') gravado pelo SQLite
    QString operacao;  ///< CRIAR_SESSAO | DELETAR_SESSAO | BANCO_CRIADO | ...
    QString detalhes;  ///< metadados livres SEM PII (IDs/contadores)
    int sessaoId = -1; ///< id da sessão; -1 = operação sem sessão associada
};

/**
 * @class GerenciadorBanco
 * @brief Persistência SQLite criptografada com Argon2id KEK/DEK (ID-07, ID-90)
 *
 * Camada: Backend (adapter de IRepositorioSessao + IRepositorioSegmentos)
 *
 * Arquitetura de chaves (CONTRACT.md §8.3 — Argon2id Mandate):
 *   senha → Argon2id(salt, m=65536, t=3, p=4) → KEK (32B)
 *   nova sessão → RAND_bytes(32) → DEK → AES-256-GCM(DEK, KEK) → sessoes.dek_enc
 *   segmento → AES-256-GCM(texto, DEK) → segmentos.texto_enc
 *
 * DIP (ID-90): KDF injetável via IDerivadorChave* no construtor.
 *   Padrão: DerivadorArgon2id (criado internamente quando derivador == nullptr).
 *   Testes: DerivadorFake (evita 64MB RAM + ~200ms por derivação nos testes).
 *
 * WAL mode: PRAGMA journal_mode=WAL — escrita crash-safe obrigatória.
 */
class GerenciadorBanco : public QObject,
                         public IRepositorioSessao,
                         public IRepositorioSegmentos,
                         public IRepositorioAliasMap {
    Q_OBJECT

public:
    /**
     * @brief Construtor com injeção opcional de derivador de chave (DIP — ID-90).
     *
     * @param derivador Ponteiro não-owning para IDerivadorChave customizado.
     *                  Se nullptr, cria DerivadorArgon2id internamente.
     *                  Deve permanecer válido durante o ciclo de vida de GerenciadorBanco.
     * @param parent    Parent Qt (opcional)
     */
    explicit GerenciadorBanco(IDerivadorChave* derivador = nullptr, QObject* parent = nullptr);
    ~GerenciadorBanco() override;

    // ── IRepositorioSessao (DIP) ── ID-118: std::expected<…, ErroDb> ──────────
    std::expected<void, ErroDb> abrirBanco(const QString& caminho, const QString& senha) override;
    std::expected<void, ErroDb> salvarSessao(const QString& nomeSessao,
                                             const QString& nomeMedico = {}) override;
    std::expected<void, ErroDb> carregarSessao(int id) override;
    std::expected<QStringList, ErroDb> listarSessoes() const override;
    std::expected<void, ErroDb> deletarSessao(int id) override;

    // ── IRepositorioSegmentos (DIP) ── ID-118 ─────────────────────────────────
    std::expected<void, ErroDb> salvarSegmento(int sessaoId, int64_t ts_ms,
                                               const QString& falanteId, const QString& texto,
                                               const QString& audioRefEnc = {},
                                               int64_t duracaoMs = 0,
                                               bool overlap = false) override;
    std::expected<QVector<SegmentoTranscricao>, ErroDb> carregarSegmentos(int sessaoId) override;
    std::expected<void, ErroDb> atualizarFalanteSegmento(int sessaoId, int64_t ts_ms,
                                                         const QString& falanteId) override;
    // W-M2: substitui o conjunto inteiro de segmentos da sessão, transacional (ver doc na porta).
    std::expected<void, ErroDb>
    substituirSegmentosSessao(int sessaoId, const QVector<SegmentoTranscricao>& finais) override;

    // ── API estendida (não falível por contrato — permanece como está) ─────────
    int sessaoAtualId() const;
    QString journalMode() const;
    bool secureDeleteAtivo() const; // ID-152: expurgo seguro de PII

    // ── Retenção de dados / expurgo administrativo (ID-47) ─────────────────────
    /**
     * @brief Expurga sessões mais antigas que @p diasRetencao (minimização LGPD).
     *
     * Operação ADMINISTRATIVA — fora da porta IRepositorioSessao (não é parte do
     * ciclo de vida normal de uma sessão; é política de retenção disparável pela UI
     * e automaticamente em abrirBanco). Cada sessão elegível é removida via
     * deletarSessao(), herdando secure_delete + VACUUM + wal_checkpoint (wipe
     * criptográfico real, ID-152/173) e o CASCADE para segmentos/alias_map.
     *
     * @param diasRetencao  Idade-limite em dias. <= 0 → no-op (retorna Ok(0)):
     *                       retenção automática desligada (default do produto).
     * @return Nº de sessões efetivamente deletadas; ou ErroDb na falha de leitura.
     *
     * Tolerância a falha parcial: se a deleção de uma sessão específica falhar, o
     * erro é registrado mas o expurgo continua nas demais. Só retorna unexpected se
     * a própria varredura (SELECT dos ids elegíveis) falhar — aí nada foi expurgado.
     */
    [[nodiscard]] std::expected<int, ErroDb> expurgarSessoesAntigas(int diasRetencao);

    // ── AliasMap (ID-16): falante_id → display_name criptografado ── ID-118 ────
    std::expected<void, ErroDb> salvarAlias(int sessaoId, const QString& falanteId,
                                            const QString& displayName) override;
    std::expected<void, ErroDb> atualizarAlias(int sessaoId, const QString& falanteId,
                                               const QString& novoNome) override;
    std::expected<QMap<QString, QString>, ErroDb> carregarAliasMap(int sessaoId) override;

    // ── Audit log (ID-34) — trilha de conformidade LGPD ────────────────────────
    /**
     * @brief Lê as entradas mais recentes do audit log (para futura UI de auditoria).
     *
     * Operação de LEITURA administrativa (fora das portas de repositório): expõe a
     * trilha de operações sensíveis (criação/deleção de sessão, criação de banco) em
     * ordem cronológica decrescente. Não falível por contrato — banco fechado ou erro
     * de leitura retorna lista vazia (a auditoria nunca derruba o chamador).
     *
     * @param limiteRegistros Máximo de entradas retornadas (mais recentes primeiro).
     * @return Lista de AuditEntry, possivelmente vazia. NUNCA contém PII.
     */
    [[nodiscard]] QList<AuditEntry> listarAuditLog(int limiteRegistros = 100) const;

private:
    void criarTabelas();

    /**
     * @brief Cifra o texto e faz o INSERT de um segmento em `segmentos` (helper).
     *
     * Caminho de cifra ÚNICO compartilhado por salvarSegmento() e
     * substituirSegmentosSessao() (W-M2) — evita duas implementações divergentes do
     * mesmo INSERT (mesma cifra AES-256-GCM com a DEK da sessão ativa). Não valida
     * sessaoId (precondição do chamador) nem abre/fecha transação — o chamador decide
     * o escopo transacional (salvarSegmento roda em autocommit; substituirSegmentosSessao
     * chama isto DENTRO de uma transação já aberta).
     */
    std::expected<void, ErroDb> inserirSegmentoCifrado(QSqlDatabase& db, int sessaoId,
                                                       int64_t ts_ms, const QString& falanteId,
                                                       const QString& texto,
                                                       const QString& audioRefEnc,
                                                       int64_t duracaoMs, bool overlap);

    /**
     * @brief Registra uma operação sensível no audit_log (ID-34 — LGPD).
     *
     * Best-effort, NÃO fatal: falha de gravação gera qWarning e prossegue — a trilha
     * de auditoria não pode bloquear a operação de negócio que a originou.
     * INVARIANTE DE PRIVACIDADE: `detalhes` recebe somente metadados (IDs, contadores,
     * nome de política). NUNCA passar nome de paciente, título de sessão ou transcrição.
     *
     * @param operacao  Verbo do evento (CRIAR_SESSAO, DELETAR_SESSAO, BANCO_CRIADO).
     * @param sessaoId  id da sessão envolvida; <= 0 grava NULL (operação sem sessão).
     * @param detalhes  Metadados livres SEM PII (default vazio).
     */
    void registrarAudit(const QString& operacao, int sessaoId = -1, const QString& detalhes = {});

    QString connectionName_;
    QByteArray kek_;
    int currentSessaoId_ = -1;

    // ID-157: instâncias DISTINTAS — uma cifra a DEK com a KEK, a outra cifra os
    // campos da sessão com a DEK. Não colapsar em uma só. Tipo estático = interface
    // (sem OpenSSL no header); concreto Criptografia criado no .cpp.
    std::unique_ptr<ICriptografia> criptoKek_; // cifra/decifra DEK com KEK
    std::unique_ptr<ICriptografia> criptoDek_; // cifra/decifra campos com DEK da sessão ativa

    // KDF injetável (ID-90): ownedDerivador_ criado se nenhum é injetado via construtor.
    // Tipo estático = interface (concreto DerivadorArgon2id criado no .cpp).
    std::unique_ptr<IDerivadorChave> ownedDerivador_;
    IDerivadorChave* derivador_; // não-owning; aponta para owned ou injetado
};
