#pragma once

#include <QObject>
#include <QString>
#include <QStringList>
#include <QByteArray>
#include <QMap>
#include <QVector>
#include <cstdint>
#include <memory>
#include <expected>
#include "foundation/IRepositorioSessao.hpp"
#include "foundation/IRepositorioSegmentos.hpp"
#include "foundation/IDerivadorChave.hpp"
#include "foundation/ICriptografia.hpp"
#include "foundation/IRepositorioAliasMap.hpp"
#include "foundation/erros_db.hpp"

// ID-157: membros guardados por INTERFACE (ICriptografia / IDerivadorChave) para
// que este header público NÃO arraste OpenSSL transitivamente. As implementações
// concretas (Criptografia, DerivadorArgon2id) são criadas no .cpp via make_unique,
// onde os headers concretos (e o OpenSSL) ficam confinados.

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
    std::expected<void, ErroDb>
        abrirBanco(const QString& caminho, const QString& senha) override;
    std::expected<void, ErroDb>
        salvarSessao(const QString& nomeSessao, const QString& nomeMedico = {}) override;
    std::expected<void, ErroDb>
        carregarSessao(int id) override;
    std::expected<QStringList, ErroDb>
        listarSessoes() const override;
    std::expected<void, ErroDb>
        deletarSessao(int id) override;

    // ── IRepositorioSegmentos (DIP) ── ID-118 ─────────────────────────────────
    std::expected<void, ErroDb>
        salvarSegmento(int sessaoId, int64_t ts_ms,
                       const QString& falanteId,
                       const QString& texto,
                       const QString& audioRefEnc = {}) override;
    std::expected<QVector<SegmentoTranscricao>, ErroDb>
        carregarSegmentos(int sessaoId) override;

    // ── API estendida (não falível por contrato — permanece como está) ─────────
    int                   sessaoAtualId() const;
    QString               journalMode() const;
    bool                  secureDeleteAtivo() const;  // ID-152: expurgo seguro de PII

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
    std::expected<void, ErroDb>
        salvarAlias(int sessaoId, const QString& falanteId,
                    const QString& displayName) override;
    std::expected<void, ErroDb>
        atualizarAlias(int sessaoId, const QString& falanteId,
                       const QString& novoNome) override;
    std::expected<QMap<QString, QString>, ErroDb>
        carregarAliasMap(int sessaoId) override;

private:
    void criarTabelas();

    QString      connectionName_;
    QByteArray   kek_;
    int          currentSessaoId_ = -1;

    // ID-157: instâncias DISTINTAS — uma cifra a DEK com a KEK, a outra cifra os
    // campos da sessão com a DEK. Não colapsar em uma só. Tipo estático = interface
    // (sem OpenSSL no header); concreto Criptografia criado no .cpp.
    std::unique_ptr<ICriptografia> criptoKek_;   // cifra/decifra DEK com KEK
    std::unique_ptr<ICriptografia> criptoDek_;   // cifra/decifra campos com DEK da sessão ativa

    // KDF injetável (ID-90): ownedDerivador_ criado se nenhum é injetado via construtor.
    // Tipo estático = interface (concreto DerivadorArgon2id criado no .cpp).
    std::unique_ptr<IDerivadorChave> ownedDerivador_;
    IDerivadorChave*                 derivador_;     // não-owning; aponta para owned ou injetado
};

