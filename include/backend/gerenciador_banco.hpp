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
#include "utils/criptografia.hpp"

/**
 * @class GerenciadorBanco
 * @brief Persistência SQLite criptografada com PBKDF2 KEK/DEK (ID-07)
 *
 * Camada: Backend (adapter de IRepositorioSessao)
 *
 * Arquitetura de chaves:
 *   senha → PBKDF2-HMAC-SHA256(salt, 100K iter) → KEK (32B)
 *   nova sessão → RAND_bytes(32) → DEK → criptografar(DEK, KEK) → sessoes.dek_enc
 *   segmento → criptografar(texto, DEK) → segmentos.texto_enc
 *
 * WAL mode: PRAGMA journal_mode=WAL — escrita crash-safe obrigatória.
 */
class GerenciadorBanco : public QObject, public IRepositorioSessao {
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
    bool        salvarSessao(const QString& nomeSessao) override;
    bool        carregarSessao(int id) override;
    QStringList listarSessoes() const override;
    bool        deletarSessao(int id) override;

    // ── API estendida ─────────────────────────────────────────────────────────
    bool                  salvarSegmento(int sessaoId, int64_t ts,
                                         const QString& falante, const QString& texto);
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
