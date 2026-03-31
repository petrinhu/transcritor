#ifndef GERENCIADOR_PROMPTS_HPP
#define GERENCIADOR_PROMPTS_HPP

#include <QString>
#include <QMap>

/**
 * @class GerenciadorPrompts
 * @brief Gerencia prompts contextuais para melhorar a precisão do Whisper
 * 
 * Camada: Middleware
 * Responsabilidade: Fornecer contextos médicos (initial prompts) para o motor
 */
class GerenciadorPrompts {
public:
    enum class Especialidade {
        Geral,
        Cardiologia,
        Neurologia,
        Psiquiatria,
        Ortopedia,
        Pediatria,
        Cirurgia,
        Ginecologia,
        Dermatologia,
        Oftalmologia
    };

    GerenciadorPrompts();
    ~GerenciadorPrompts() = default;

    /**
     * @brief Obtém o prompt ideal para a especialidade
     * @param esp Especialidade selecionada
     * @return String de prompt formatada para o Whisper
     */
    QString obterPrompt(Especialidade esp) const;

    /**
     * @brief Obtém lista de nomes das especialidades para UI
     */
    static QStringList listarEspecialidades();

private:
    QMap<Especialidade, QString> m_prompts;
    void inicializarPrompts();
};

#endif // GERENCIADOR_PROMPTS_HPP
