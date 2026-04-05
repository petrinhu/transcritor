#ifndef GERENCIADOR_BANCO_HPP
#define GERENCIADOR_BANCO_HPP

#include <QObject>
#include <QString>
#include <QStringList>
#include <QByteArray>
#include <QMap>
#include <vector>
#include <cstdint>
#include "foundation/IRepositorioSessao.hpp"
#include "foundation/IRepositorioSegmentos.hpp"
#include "utils/criptografia.hpp"

/**
 * @class GerenciadorBanco
 * @brief Persistência SQLite criptografada com Argon2id KEK/DEK (ID-07)
 *
 * Camada: Backend (adapter de IRepositorioSessao + IRepositorioSegmentos)
 *
 * Arquitetura de chaves (CONTRACT.md §8.3 — Argon2id Mandate):
 *   senha → Argon2id(salt, m=65536, t=3, p=4) → KEK (32B)
 *   nova sessão → RAND_bytes(32) → DEK → AES-256-GCM(DEK, KEK) → sessoes.dek_enc
 *   segmento → AES-256-GCM(texto, DEK) → segmentos.texto_enc
 *
 * TODO ID-90: extrair derivarKek() para IDerivadorChave port + DerivadorArgon2id adapter (DIP)
 *
 * WAL mode: PRAGMA journal_mode=WAL — escrita crash-safe obrigatória.
 */
class GerenciadorBanco : public QObject, public IRepositorioSessao, public IRepositorioSegmentos {
    Q_OBJECT

public:
    struct Segmento {
        int     id;
        int     sessaoId;
        int64_t timestampMs;
        QString falante;
        QString texto;  // já descriptografado ao carregar
    };

    explicit GerenciadorBanco(QObject* parent = nullptr);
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
                                        const QString& displayName);
    bool                    atualizarAlias(int sessaoId, const QString& falanteId,
                                           const QString& novoNome);
    QMap<QString, QString>  carregarAliasMap(int sessaoId);

private:
    void       criarTabelas();
    QByteArray derivarKek(const QString& senha, const QByteArray& salt) const;

    QString      connectionName_;
    QByteArray   kek_;
    int          currentSessaoId_ = -1;
    Criptografia criptoKek_;   // cifra/decifra DEK com KEK
    Criptografia criptoDek_;   // cifra/decifra campos com DEK da sessão ativa
};

#endif // GERENCIADOR_BANCO_HPP
