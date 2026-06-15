#pragma once

#include "foundation/segmento_transcricao.hpp"
#include <QDialog>
#include <QVector>
#include <QMap>
#include <QString>
#include <QStringList>
#include <memory>

class QPushButton;
class QLineEdit;
class QVBoxLayout;
class QLabel;

/**
 * @class DialogoRevisaoFalantes
 * @brief Diálogo modal bloqueante do gate de revisão nominal NO EXPORT (ID-293b).
 *
 * Camada: Frontend. Standalone QDialog (mesmo padrão de DoctorLock) — instanciável
 * e dirigível sob QT_QPA_PLATFORM=offscreen, logo headless-testável.
 *
 * Lista cada falante PENDENTE (rótulo genérico, ver GateRevisaoFalantes) com:
 *   - um campo de nome (objectName "nome_<falante_id>") + botão "Aplicar"
 *     (objectName "aplicar_<falante_id>") para NOMEAR;
 *   - um botão "Descartar como ruído" (objectName "descartar_<falante_id>") que
 *     remove o falante e seus segmentos do conjunto a EXPORTAR.
 *
 * Botões de rodapé: "Exportar" (objectName "botaoExportar", habilitado só com
 * zero pendências) e "Cancelar" (objectName "botaoCancelar", aborta o export).
 *
 * O diálogo NÃO persiste nada por si: ao nomear emite falanteNomeado(id, nome)
 * para a janela gravar no AliasMap cifrado (reusa o caminho existente). Ao
 * aceitar, expõe descartados() e aliasesFinais() para a janela filtrar/exportar.
 */
class DialogoRevisaoFalantes : public QDialog {
    Q_OBJECT

public:
    /**
     * @param pendentes IDs opacos dos falantes pendentes (GateRevisaoFalantes::pendentes).
     * @param aliases   Aliases atuais (display name por falante_id) — só leitura.
     * @param parent    Janela-mãe.
     */
    explicit DialogoRevisaoFalantes(const QStringList&            pendentes,
                                    const QMap<QString, QString>& aliases,
                                    QWidget*                      parent = nullptr);
    ~DialogoRevisaoFalantes() override;

    /// IDs descartados como ruído (a janela exclui seus segmentos do export).
    [[nodiscard]] QStringList descartados() const;

    /// Aliases após as nomeações feitas no diálogo (para o conjunto a exportar).
    [[nodiscard]] QMap<QString, QString> aliasesFinais() const;

signals:
    /// Emitido a cada nomeação aplicada — a janela persiste no AliasMap cifrado.
    void falanteNomeado(const QString& falanteId, const QString& novoNome);

private:
    void construirUi();
    void aplicarNome(const QString& falanteId);
    void descartar(const QString& falanteId);
    void reavaliarPendencias();

    struct Impl;
    std::unique_ptr<Impl> d_;
};
