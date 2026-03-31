#include "middleware/gerenciador_prompts.hpp"
#include <QStringList>

GerenciadorPrompts::GerenciadorPrompts() {
    inicializarPrompts();
}

void GerenciadorPrompts::inicializarPrompts() {
    // Prompt Geral: Termos comuns de anamnese e exame físico
    m_prompts[Especialidade::Geral] = 
        "Relatório médico de anamnese, exame físico e conduta terapêutica. "
        "Termos: paciente, diagnóstico, prescrição, medicação, sintomas, evolução, "
        "hipótese diagnóstica, tratamento, repouso, dieta, exames laboratoriais.";

    // Cardiologia: Termos específicos de hemodinâmica e ritmos
    m_prompts[Especialidade::Cardiologia] = 
        "Consulta cardiológica. Termos: eletrocardiograma, sopro sistólico, "
        "insuficiência cardíaca, fibrilação atrial, pressão arterial sistólica, "
        "frequência cardíaca, bradicardia, taquicardia, ecocardiograma, betabloqueador.";

    // Neurologia: Reflexos e nervos
    m_prompts[Especialidade::Neurologia] = 
        "Exame neurológico. Termos: cefaleia, convulsão, paresia, parestesia, "
        "esclerose múltipla, acidente vascular cerebral, AVC, reflexos osteotendinosos, "
        "pares cranianos, ressonância magnética encefálica.";

    // Ortopedia: Ossos e ligamentos
    m_prompts[Especialidade::Ortopedia] = 
        "Avaliação ortopédica. Termos: fratura, luxação, ligamento cruzado, "
        "menisco, raio-x, imobilização, osteoporose, bursite, tendinite, "
        "fisioterapia, coluna cervical, lombalgia.";

    // Pediatria: Desenvolvimento infantil
    m_prompts[Especialidade::Pediatria] = 
        "Puericultura e pediatria. Termos: crescimento, desenvolvimento motor, "
        "vacinação, aleitamento materno, introdução alimentar, febre, tosse, "
        "bronquiolite, pediatra, curvas de crescimento.";

    // Cirurgia: Procedimentos e materiais
    m_prompts[Especialidade::Cirurgia] = 
        "Relatório cirúrgico e anestésico. Termos: incisão, sutura, hemostasia, "
        "anestesia geral, bloco cirúrgico, pós-operatório, dreno, laparoscopia, "
        "procedimento invasivo, assepsia, antissepsia.";
}

QString GerenciadorPrompts::obterPrompt(Especialidade esp) const {
    return m_prompts.value(esp, m_prompts[Especialidade::Geral]);
}

QStringList GerenciadorPrompts::listarEspecialidades() {
    return {
        "Clínica Geral",
        "Cardiologia",
        "Neurologia",
        "Psiquiatria",
        "Ortopedia",
        "Ginecologia/Obstetrícia",
        "Dermatologia",
        "Oftalmologia",
        "Pediatria",
        "Cirurgia"
    };
}
"
        "astigmatismo, glaucoma, catarata, fundo de olho, retina, pressão intraocular, "
        "lentes de contato, córnea, conjuntivite.";

    // Pediatria: Desenvolvimento infantil
    m_prompts[Especialidade::Pediatria] = 
        "Puericultura e pediatria. Termos: crescimento, desenvolvimento motor, "
        "vacinação, aleitamento materno, introdução alimentar, febre, tosse, "
        "bronquiolite, pediatra, curvas de crescimento.";

    // Cirurgia: Procedimentos e materiais
    m_prompts[Especialidade::Cirurgia] = 
        "Relatório cirúrgico e anestésico. Termos: incisão, sutura, hemostasia, "
        "anestesia geral, bloco cirúrgico, pós-operatório, dreno, laparoscopia, "
        "procedimento invasivo, assepsia, antissepsia.";
}

QString GerenciadorPrompts::obterPrompt(Especialidade esp) const {
    return m_prompts.value(esp, m_prompts[Especialidade::Geral]);
}

QStringList GerenciadorPrompts::listarEspecialidades() {
    return {
        "Clínica Geral",
        "Cardiologia",
        "Neurologia",
        "Ortopedia",
        "Pediatria",
        "Cirurgia"
    };
}
