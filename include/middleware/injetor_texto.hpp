#ifndef INJETOR_TEXTO_HPP
#define INJETOR_TEXTO_HPP

#include <QString>
#include <QObject>
#include <QtDBus/QtDBus>

/**
 * @class InjetorTexto
 * @brief Responsável por injetar texto no sistema via protocolos Wayland/DBus
 * 
 * Camada: Middleware
 * Responsabilidade: Automação de escrita (Substitui o antigo conceito de xdo)
 */
class InjetorTexto : public QObject {
    Q_OBJECT
public:
    explicit InjetorTexto(QObject* parent = nullptr);
    ~InjetorTexto() = default;

    /**
     * @brief Injeta uma string simulando pressionamento de teclas
     * @param texto O conteúdo a ser "digitado"
     */
    void injetarTexto(const QString& texto);

private:
    bool m_dbusDisponivel;
    void enviarTecla(uint32_t keycode, bool pressed);
};

#endif // INJETOR_TEXTO_HPP
