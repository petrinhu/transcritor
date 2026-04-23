#ifndef GERENCIADOR_BANCO_HPP
#define GERENCIADOR_BANCO_HPP

#include <QObject>
#include <QString>
#include <QStringList>
#include <QByteArray>
#include <QMap>
#include <vector>
#include <cstdint>
#include <memory>
#include "foundation/IRepositorioSessao.hpp"
#include "foundation/IRepositorioSegmentos.hpp"
#include "foundation/IDerivadorChave.hpp"
#include "foundation/IRepositorioAliasMap.hpp"
#include "backend/derivador_argon2id.hpp"
#include "utils/criptografia.hpp"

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
    struct Segmento {
        int     id;
        int     sessaoId;
        int64_t timestampMs;
        QString falante;
        QString texto;  // já descriptografado ao carregar
    };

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

    // ── IRepositorioSessao (DIP) ──────────────────────────────────────────────
    bool        abrirBanco(const QString& caminho, const QString& senha) override;
    bool        salvarSessao(const QString& nomeSessao,
                             const QString& nomeMedico = {}) override;
    bool        carregarSessao(int id) override;
    QStringList listarSessoes() const override;
    bool        deletarSessao(int id) override;

    // ── IRepositorioSegmentos (DIP) ────────────────────────────────────────────
    bool        salvarSegmento(int sessaoId, int64_t ts_ms,
                               const QString& falanteId,
                               const QString& texto,
                               const QString& audioRefEnc = {}) override;

    // ── API estendida (leitura: não faz parte de IRepositorioSegmentos) ────────
    std::vector<Segmento> carregarSegmentos(int sessaoId);
    int                   sessaoAtualId() const;
    QString               journalMode() const;

    // ── AliasMap (ID-16): falante_id → display_name criptografado ─────────────
    bool                    salvarAlias(int sessaoId, const QString& falanteId,
                                        const QString& displayName) override;
    bool                    atualizarAlias(int sessaoId, const QString& falanteId,
                                           const QString& novoNome) override;
    QMap<QString, QString>  carregarAliasMap(int sessaoId) override;

private:
    void criarTabelas();

    QString      connectionName_;
    QByteArray   kek_;
    int          currentSessaoId_ = -1;
    Criptografia criptoKek_;   // cifra/decifra DEK com KEK
    Criptografia criptoDek_;   // cifra/decifra campos com DEK da sessão ativa

    // KDF injetável (ID-90): ownedDerivador_ criado se nenhum é injetado via construtor
    std::unique_ptr<DerivadorArgon2id> ownedDerivador_;
    IDerivadorChave*                   derivador_;     // não-owning; aponta para owned ou injetado
};

#endif // GERENCIADOR_BANCO_HPP
