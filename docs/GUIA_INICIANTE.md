# Guia do Iniciante: Transcritor Médico

> Um manual escrito para você que **não entende nada de computação**.
> Não tem problema. Aqui a gente explica cada palavra difícil na hora que ela aparece,
> com exemplos do dia a dia. Leia com calma, no seu ritmo. Nada aqui vai quebrar.

Bem-vindo(a). Este guia é para o médico, a médica, a secretária, o secretário ou qualquer
pessoa que vai **usar** o programa Transcritor Médico no consultório, sem precisar saber
nada de tecnologia. Você vai aprender o que o programa faz, por que ele é seguro, e como
usá-lo passo a passo, como se fosse uma receita de bolo.

---

## Índice

1. [O que é este programa e para que serve](#1-o-que-é-este-programa-e-para-que-serve)
2. [Por que é seguro e privado](#2-por-que-é-seguro-e-privado)
3. [O que você precisa antes de começar](#3-o-que-você-precisa-antes-de-começar)
4. [Como o programa é instalado pela primeira vez](#4-como-o-programa-é-instalado-pela-primeira-vez)
5. [A primeira vez que você abre: o Assistente de Configuração](#5-a-primeira-vez-que-você-abre-o-assistente-de-configuração)
   - [5.1 Tela 1: Boas-vindas e privacidade](#51-tela-1-boas-vindas-e-privacidade)
   - [5.2 Tela 2: Escolher o microfone](#52-tela-2-escolher-o-microfone)
   - [5.3 Tela 3: Escolher o modelo de transcrição](#53-tela-3-escolher-o-modelo-de-transcrição)
   - [5.4 Tela 4: O modelo que separa quem falou](#54-tela-4-o-modelo-que-separa-quem-falou)
   - [5.5 Tela 5: Tudo pronto](#55-tela-5-tudo-pronto)
6. [Como usar no dia a dia](#6-como-usar-no-dia-a-dia)
   - [6.1 Ensinar o programa a reconhecer a sua voz (uma vez só)](#61-ensinar-o-programa-a-reconhecer-a-sua-voz-uma-vez-só)
   - [6.2 Começar uma transcrição](#62-começar-uma-transcrição)
   - [6.3 Ver o texto aparecer com os nomes](#63-ver-o-texto-aparecer-com-os-nomes)
   - [6.4 Pausar, retomar e parar](#64-pausar-retomar-e-parar)
   - [6.5 Salvar e exportar a consulta](#65-salvar-e-exportar-a-consulta)
   - [6.6 Recursos extras úteis](#66-recursos-extras-úteis)
7. [Onde ficam meus dados e como são protegidos](#7-onde-ficam-meus-dados-e-como-são-protegidos)
8. [Perguntas frequentes e "deu problema?"](#8-perguntas-frequentes-e-deu-problema)
9. [Dicionário de palavras técnicas](#9-dicionário-de-palavras-técnicas)

---

## 1. O que é este programa e para que serve

O **Transcritor Médico** é um programa de computador que **escuta uma consulta e a transforma
em texto escrito automaticamente**. Em vez de você digitar o que foi dito ou ditar para alguém
anotar, o programa ouve pelo microfone e vai escrevendo na tela enquanto a conversa acontece.

Ele faz mais do que só escrever: ele também tenta **separar quem está falando**. Quando o médico
fala, o texto aparece marcado como do médico (em **negrito**); quando o paciente fala, aparece
marcado como do paciente. Assim, no fim, você tem um registro organizado, parecido com o roteiro
de uma peça de teatro, mostrando cada fala e quem disse cada coisa.

No fim da consulta, você pode **salvar esse texto** em um arquivo no seu próprio computador, ou
**copiá-lo** para colar no prontuário, num documento, ou onde você precisar. Tudo isso acontece
dentro do seu computador, sem precisar de internet e sem mandar nada para fora.

> 💡 **Em palavras simples:**
> Imagine uma secretária invisível, supereficiente, que fica sentada na consulta anotando tudo
> o que cada pessoa fala, e ainda escreve o nome de quem falou ao lado de cada frase. No fim,
> ela te entrega o caderno todo organizado. Esse programa é essa secretária, só que dentro do
> computador.

---

## 2. Por que é seguro e privado

Informação de saúde é uma das coisas mais delicadas que existem. Por isso este programa foi
feito desde o começo pensando em proteger os dados do paciente. Existem três proteções principais,
e vamos explicar cada uma com calma.

### Ele funciona "offline": nada vai para a internet

O programa faz **tudo dentro do seu próprio computador**. Ele não envia o áudio nem o texto da
consulta para a internet, para nenhuma empresa, para nenhuma "nuvem". O que é falado fica só
naquela máquina.

> 💡 **Em palavras simples: o que é "offline"?**
> "Offline" quer dizer "fora da internet", desconectado. É o contrário de mandar uma foto pelo
> WhatsApp (que sai do seu celular e vai parar nos servidores de outra empresa). Aqui, é como
> escrever num caderno que nunca sai da gaveta da sua sala: ninguém de fora tem como ver.

> 💡 **Em palavras simples: o que é "a nuvem"?**
> "A nuvem" é o apelido para os computadores gigantes de outras empresas, espalhados pelo mundo,
> onde muitos aplicativos guardam seus dados. Este programa **não usa a nuvem**. Tudo fica na sua
> própria máquina.

### Os dados ficam embaralhados (criptografados)

Quando o programa guarda a consulta no computador, ele **embaralha** o conteúdo de um jeito que
só o seu programa, na sua máquina, consegue desembaralhar. Se alguém copiasse o arquivo e tentasse
abrir, veria só um amontoado de símbolos sem sentido.

> 💡 **Em palavras simples: o que é "criptografia"?**
> Criptografia é embaralhar uma informação com um "cadeado" secreto, de modo que só quem tem a
> "chave" consegue ler de novo. É como escrever um bilhete em um código que só você e a pessoa
> certa entendem. Mesmo que o bilhete caia na mão de outra pessoa, ela não vai conseguir ler.
> A "chave" que abre esses dados fica guardada num cofre do próprio sistema operacional do seu
> computador, separada dos arquivos, para ficar ainda mais protegida.

### Ele respeita a LGPD

A **LGPD** é a Lei Geral de Proteção de Dados do Brasil. Ela diz, em resumo, que dados pessoais
(e principalmente dados de saúde) precisam ser tratados com muito cuidado e segurança. Este programa
foi feito para seguir essas regras: ele protege as informações, não espalha dados por aí e permite
apagar definitivamente o que não é mais necessário.

> 💡 **Em palavras simples: o que é "LGPD"?**
> É a lei brasileira que protege as suas informações pessoais e as dos seus pacientes. Pense nela
> como o "código de ética" das informações: existem regras claras de como guardar, usar e descartar
> os dados das pessoas com responsabilidade.

> ⚠️ **Atenção importante:** mesmo com toda essa proteção, **você continua responsável** pelos
> arquivos que decidir salvar ou copiar. Quando você exporta uma consulta para um arquivo de texto,
> aquele arquivo fica legível (não embaralhado), para você poder usá-lo. Guarde esses arquivos em
> lugar seguro e não os deixe em pastas compartilhadas com pessoas não autorizadas. O próprio
> programa te lembra disso na hora de salvar.

---

## 3. O que você precisa antes de começar

Para usar o programa, você precisa de poucas coisas:

1. **Um computador com o sistema Linux, na versão de tela chamada KDE Plasma.**
   - O "sistema" é o programa principal que faz o computador funcionar (o equivalente ao Windows
     da Microsoft ou ao macOS da Apple). Este programa foi feito para um sistema chamado **Linux**,
     numa aparência chamada **KDE Plasma**.
   - Na prática, **alguém da área de tecnologia já terá preparado esse computador para você**. Você
     não precisa instalar nem entender o Linux. Quando ligar a máquina, é só usar.

   > 💡 **Em palavras simples: o que é "sistema operacional"?**
   > É o programa-base que faz o computador funcionar e onde todos os outros programas rodam.
   > Windows, macOS e Linux são exemplos. Você não precisa mexer nisso: é só o "chão" onde o
   > Transcritor anda.

2. **Um microfone.**
   - Pode ser o microfone embutido do notebook, um microfone de mesa, um headset (fone com microfone)
     ou um microfone de lapela. Quanto mais perto da boca e quanto menos barulho de fundo, melhor o
     texto sai correto.

   > 💡 **Dica:** ambientes silenciosos dão resultados muito melhores. Ventilador, ar-condicionado
   > barulhento, TV ligada e conversas ao fundo atrapalham a transcrição.

3. **Espaço livre no computador.**
   - O programa precisa baixar um "cérebro" de inteligência artificial (explicado na seção 5) que
     pode ocupar de cerca de 75 megabytes a alguns gigabytes, dependendo da opção escolhida. Isso é
     baixado **uma única vez**, na primeira configuração. Não se preocupe com os números agora: o
     próprio programa te ajuda a escolher a opção certa para a sua máquina.

Você **não precisa** de:
- Conta, cadastro, login ou senha de algum site.
- Internet para usar no dia a dia (só é preciso internet **uma vez**, na primeira configuração, para
  baixar o "cérebro" do programa).
- Saber programar ou entender de computador.

---

## 4. Como o programa é instalado pela primeira vez

Aqui vem uma parte honesta e importante: **a instalação inicial deste programa precisa ser feita por
uma pessoa com conhecimento técnico** (alguém de TI, suporte técnico, ou o profissional que montou o
sistema para você). Isso acontece **uma única vez**. Depois de instalado, **você** usa normalmente,
sem precisar de ajuda técnica para o dia a dia.

Por que é assim? Porque este programa é distribuído como **código-fonte**, e o código-fonte precisa
ser "montado" (transformado em um programa que abre com um clique) antes do primeiro uso.

> 💡 **Em palavras simples: o que é "código-fonte"?**
> Código-fonte é a "receita" escrita do programa, na linguagem que os programadores usam. Sozinha,
> a receita não funciona: alguém precisa "cozinhar" a receita para virar o prato pronto. Esse
> "cozinhar" tem um nome técnico: **compilar**. É um passo que a pessoa técnica faz uma vez.

> 💡 **Em palavras simples: o que é "instalar" e "compilar"?**
> - **Instalar** é colocar um programa no computador para que ele fique pronto para usar.
> - **Compilar** é transformar a "receita" (código-fonte) no programa de verdade que você abre e usa.
> Pense numa marcenaria: o projeto da cadeira no papel é o código-fonte; montar a cadeira de verdade
> a partir do projeto é compilar; deixar a cadeira pronta na sua sala é instalar.

**O que você precisa saber, na prática:**

- Peça para a pessoa de TI **instalar e deixar o programa pronto** (ela vai usar ferramentas técnicas
  como CMake e bibliotecas do Qt e do C++; você não precisa entender isso).
- Depois de pronto, deve haver um **ícone** ou um **atalho** para abrir o programa, como qualquer
  outro aplicativo. O nome interno do programa é **transcritor**.
- A partir daí, **abrir é só dar dois cliques no ícone** (ou um clique, dependendo de como o seu
  computador estiver configurado).

> 📝 **[CONFIRMAR]** Os comandos exatos de instalação/compilação, o local exato do ícone e o atalho
> da área de trabalho dependem de como a pessoa técnica configurou a sua máquina. Peça a ela para
> deixar um **atalho na área de trabalho** com o nome "Transcritor Médico" e anotar para você onde
> clicar. Este guia foca no **uso depois de instalado**.

---

## 5. A primeira vez que você abre: o Assistente de Configuração

Na **primeira vez** que você abrir o programa, vai aparecer um **Assistente de Configuração**, também
chamado de **Wizard** (palavra em inglês para "assistente"). Ele é uma sequência de telas que te guia,
uma de cada vez, para deixar tudo pronto.

> 💡 **Em palavras simples: o que é um "assistente / wizard"?**
> É um guia passo a passo que aparece na tela, com botões de "Avançar" e "Voltar", levando você pela
> mão até terminar a configuração. É como o atendente de uma loja que vai te explicando cada etapa
> de um cadastro, sem deixar você se perder.

⚠️ **Importante:** nesse primeiro uso, o assistente é **obrigatório**. Você **não consegue** fechar,
cancelar ou pular essa configuração inicial: é preciso ir até o fim. Isso foi feito de propósito,
para garantir que o programa esteja corretamente preparado antes de você usá-lo numa consulta de
verdade. Pode ficar tranquilo(a): são poucas telas e o assistente explica tudo.

Os botões que você vai ver na parte de baixo de cada tela:
- **Avançar** (ou "Próximo"): vai para a tela seguinte.
- **Voltar**: volta para a tela anterior, se você quiser revisar algo.
- **Concluir** (ou "Finalizar"): aparece na última tela, para terminar.

A seguir, vamos ver cada tela.

### 5.1 Tela 1: Boas-vindas e privacidade

A primeira tela dá as boas-vindas e te explica, de forma curta, que o programa funciona 100% dentro
do seu computador, sem mandar nada para a internet. É a mesma ideia da [Seção 2](#2-por-que-é-seguro-e-privado)
deste guia.

No rodapé dessa tela existe uma opção marcável (uma "caixinha de marcar") escrita
**"Exibir este assistente ao iniciar o sistema"**:

- Se ela ficar **marcada**, o assistente vai aparecer toda vez que você abrir o programa. Útil no
  começo, enquanto você está aprendendo.
- Se você **desmarcar**, o assistente não aparece mais sozinho nas próximas vezes (mas o programa
  sempre pode reabri-lo se perceber que falta alguma configuração).

> 💡 **Em palavras simples: o que é uma "caixinha de marcar" (checkbox)?**
> É aquele quadradinho que você clica para ligar ou desligar uma opção. Quando tem um "✓" dentro,
> está **ligada**; quando está vazia, está **desligada**.

**O que fazer nesta tela:** leia o aviso de privacidade, deixe a caixinha como preferir e clique
em **Avançar**.

### 5.2 Tela 2: Escolher o microfone

Aqui você diz ao programa **qual microfone** ele deve escutar. A tela mostra uma lista com os
microfones que o computador encontrou.

Passo a passo:

1. Na lista escrita **"Microfone:"**, clique e escolha o microfone que você vai usar.
   (Se você não tiver certeza de qual é, escolha o primeiro e teste; veja o passo 2.)
2. Clique no botão **"Testar microfone"** e **fale alguma coisa** em voz normal por uns 2 segundos:
   pode ser "alô, teste, um, dois, três".
3. Observe a **barrinha de nível** que se mexe enquanto você fala. Ela mostra o quanto o programa
   está ouvindo a sua voz.
4. Em poucos segundos aparece o resultado:
   - **"✅ Sinal detectado: microfone funcionando"** quer dizer que está tudo certo. Pode avançar.
   - **"⚠️ Microfone sem sinal"** quer dizer que o programa não ouviu nada. Nesse caso:
     - Verifique se o microfone está ligado e conectado.
     - Tente escolher **outro microfone** na lista e testar de novo.
     - Veja se o computador deu **permissão** para o programa usar o microfone (a pessoa de TI pode
       ajudar com isso).

> 💡 **Em palavras simples: o que é uma "barra de nível" de áudio?**
> É um indicador visual, parecido com aquelas barrinhas que sobem e descem em aparelho de som,
> mostrando o volume captado. Quanto mais alto você fala, mais a barra sobe. Se ela não se mexe,
> o microfone não está chegando som ao programa.

**O que fazer nesta tela:** escolha o microfone, teste, confirme que aparece "Sinal detectado" e
clique em **Avançar**.

### 5.3 Tela 3: Escolher o modelo de transcrição

Esta é a tela do "cérebro" do programa: aqui você escolhe a **inteligência artificial** que vai
transformar voz em texto.

> 💡 **Em palavras simples: o que é "inteligência artificial" e "modelo"?**
> Inteligência artificial (ou **IA**) é um programa que aprendeu a fazer uma tarefa observando muitos
> exemplos; neste caso, aprendeu a entender fala e escrever o que foi dito. Um **modelo** é esse
> "cérebro" já treinado, guardado em um arquivo. É como um funcionário muito treinado: existem versões
> mais leves e rápidas (mas que erram um pouco mais) e versões mais pesadas e precisas (mas que pedem
> um computador mais forte).

> 💡 **Em palavras simples: o que é "transcrição"?**
> Transcrição é o ato de passar para o papel (ou para a tela) aquilo que foi falado. Transformar fala
> em texto escrito.

Nesta tela você vê duas escolhas:

1. **Engine de transcrição** (o "motor" que faz o trabalho). O programa já vem com motores prontos;
   o recomendado para o português do Brasil é o **Whisper.cpp** (que costuma vir já selecionado).
   Alguns motores podem aparecer escritos como **"(não instalado)"** e ficam acinzentados; esses não
   estão disponíveis, então é só ignorar e usar um dos disponíveis.

   > 💡 **Em palavras simples: o que é um "engine"?**
   > "Engine" é uma palavra inglesa para "motor". É a parte do programa que faz o trabalho pesado de
   > entender a fala. Você não precisa escolher: pode deixar o que já vem marcado.

2. **Modelo**: abaixo do motor, há uma lista de modelos, do mais leve ao mais pesado. Cada um vem
   com uma etiqueta que ajuda a decidir, por exemplo:
   - **[CPU ✅]**: funciona bem usando o processador comum do computador.
   - **[GPU ✅]**: funciona bem usando a placa de vídeo (mais rápida, se o computador tiver uma boa).
   - **[CPU ⚠️ Lento]**: funciona, mas pode ficar lento na sua máquina.
   - **★ Recomendado**: o programa já analisou o seu computador e **marcou para você** a melhor
     opção. **Na dúvida, use a recomendada.**

   > 💡 **Em palavras simples: o que são "CPU" e "GPU"?**
   > - **CPU** é o "cérebro geral" do computador, que faz um pouco de tudo (o processador principal).
   > - **GPU** é uma peça extra, especializada em cálculos pesados e imagens (a placa de vídeo). Quando
   >   o computador tem uma boa GPU, o programa fica mais rápido. Se não tiver, ele usa a CPU normalmente.

Passo a passo:

1. Deixe o **motor recomendado** selecionado (geralmente Whisper.cpp).
2. Na lista de modelos, clique no que tiver a estrela **★ Recomendado**.
3. Clique no botão **"Baixar Modelo Selecionado"**.
4. Uma **barra de progresso** vai mostrar o download andando (precisa de internet **só agora**, neste
   passo). Aguarde até aparecer a mensagem **"Modelo ... pronto! ✅"**.
5. Quando ficar pronto, clique em **Avançar**.

   > 💡 **Em palavras simples: o que é "download" e "barra de progresso"?**
   > **Download** é baixar um arquivo da internet para o seu computador. A **barra de progresso** é
   > aquela barrinha que enche da esquerda para a direita mostrando quanto já foi baixado (como o
   > carregamento de um vídeo).

   > ⚠️ Existe também uma opção chamada **"Usar URL/FTP customizada"** para baixar de um endereço
   > diferente. **Não use isso** a menos que a pessoa de TI tenha pedido: ela serve para casos
   > especiais e exige saber o endereço certo. Para o uso normal, ignore essa opção.

### 5.4 Tela 4: O modelo que separa quem falou

Lembra que o programa separa **quem está falando** (médico e paciente)? Para fazer isso, ele usa um
segundo "cérebro", especializado em **reconhecer vozes diferentes**. Esta tela serve para baixar esse
segundo modelo.

> 💡 **Em palavras simples: o que é "diarização"?**
> "Diarização" é uma palavra técnica para **descobrir quem falou em cada momento** de uma gravação.
> É o que faz o texto sair organizado, com o nome de cada pessoa ao lado da sua fala. Pense num
> programa de rádio com vários participantes: a diarização é o que permite escrever "[Locutor]:" e
> "[Convidado]:" na frente de cada frase, sem confundir as vozes.

A tela explica que esse modelo é o que permite distinguir o médico de um ou mais pacientes, e mostra
uma etiqueta dizendo se o seu computador tem memória suficiente (geralmente sim, pois esse modelo é leve).

Passo a passo:

1. Leia a explicação na tela.
2. Clique no botão **"Baixar Modelo de Voz"**.
3. Aguarde a barra de progresso encher e aparecer **"Modelo pronto! ✅"**.
4. Clique em **Avançar**.

### 5.5 Tela 5: Tudo pronto

A última tela é a mais simples: ela só avisa que **a configuração terminou com sucesso** e que você
já pode começar a usar o programa.

**O que fazer:** clique em **Concluir** (ou "Finalizar"). O assistente fecha e o programa principal
abre. Pronto: a configuração inicial está completa e você não vai precisar repeti-la.

---

## 6. Como usar no dia a dia

Configuração feita, agora vem a parte boa: usar de verdade. A tela principal do programa tem, de
forma geral:

- Uma **área grande de texto** no centro (onde a transcrição aparece).
- Uma **lista de falantes** na lateral (médico, paciente 1, paciente 2...).
- Um **histórico** das consultas anteriores na lateral.
- Botões grandes de **🎤 Gravar** (verde) e **⏹ Parar** (vermelho) na parte de baixo.
- Uma área de **Exportar**, com formatos para salvar (MD, SRT, TXT, JSON, PDF).

### 6.1 Ensinar o programa a reconhecer a sua voz (uma vez só)

Antes de usar pela primeira vez, vale a pena **calibrar a sua voz** de médico(a). Isso ensina o
programa a reconhecer que é **você** quem está falando, para marcar suas falas corretamente como
"médico". Essa tela tem o nome de **DoctorLock: Calibração de Voz**. A calibração é opcional e feita
uma vez só: o programa grava um trechinho da sua voz e guarda esse "padrão" para, depois, reconhecer
automaticamente quando é você quem está falando durante a consulta.

> 💡 **Em palavras simples: o que é "calibrar"?**
> Calibrar é ajustar um aparelho para que ele funcione certinho para a sua situação específica.
> É como ajustar o banco e os espelhos de um carro antes de dirigir: você faz uma vez e fica
> confortável dali em diante.

Passo a passo:

1. Abra a tela de calibração de voz. **[CONFIRMAR: onde abrir a calibração na interface]**
2. No campo **"Nome do médico"**, confira ou escreva o seu nome: é assim que suas falas vão aparecer.
3. Clique em **"Iniciar Calibração"**.
4. **Fale naturalmente por cerca de 5 segundos.** Pode falar qualquer coisa em tom normal, por
   exemplo, contar uma frase do dia a dia. Uma barrinha mostra o progresso desses 5 segundos.
5. Quando terminar, o programa guarda o "jeito" da sua voz. Pronto.

> ⚠️ **Importante:** faça a calibração **com a gravação parada**. Se já houver uma consulta sendo
> gravada, o programa não deixa calibrar (e avisa "Sessão em andamento: pare a gravação antes de
> calibrar"). Isso é proposital, para não atrapalhar uma gravação em andamento.

### 6.2 Começar uma transcrição

Quando a consulta começar:

1. Clique no botão grande **🎤 Gravar** (verde), na parte de baixo da tela. (Atalho de teclado:
   segure a tecla **Ctrl** e aperte **R**.)
2. O botão muda de cor e o programa começa a escutar. No alto/rodapé aparece **"🎤 Gravando..."**.
3. Conduza a consulta normalmente. **Fale claro**, sem pressa, evitando que médico e paciente falem
   ao mesmo tempo (isso ajuda muito na separação das falas).

> 💡 **Em palavras simples: o que é um "atalho de teclado"?**
> É uma combinação de teclas que faz a mesma coisa que clicar num botão, só que mais rápido.
> "Ctrl+R" quer dizer: segure a tecla **Ctrl** e, sem soltar, aperte a tecla **R**. Você pode
> sempre usar o botão na tela em vez do atalho; fica a seu critério.

### 6.3 Ver o texto aparecer com os nomes

Enquanto você fala, o texto vai surgindo sozinho na área central. Cada fala aparece mais ou menos
assim:

```
[14:32:05] - [Dr. Fulano]: Bom dia, o que trouxe a senhora ao consultório?
[14:32:11] - [Paciente 1]: Estou com uma dor de cabeça há três dias.
```

O que cada parte significa:

- **[14:32:05]**: o horário em que a fala aconteceu.
- **[Dr. Fulano]**: quem falou. As falas do **médico** aparecem em **negrito**, para destacar.
  As falas dos **pacientes** aparecem com peso normal, cada um com uma **cor diferente** na lista
  lateral, para você distinguir rapidamente.
- O texto depois dos dois-pontos é o que foi dito.

Na lateral, na **lista de falantes**, você pode **renomear** cada pessoa. Por padrão pode aparecer
"Paciente 1", "Paciente 2" etc. Se quiser, dê dois cliques no nome e troque pelo nome real (por
exemplo, "Maria"). O texto se atualiza com o novo nome.

> 💡 **Dica:** o programa pode demorar uns segundos para "decidir" quem falou. É normal: ele primeiro
> escreve a frase e depois acerta o nome do falante. Não se assuste se o nome aparecer um instante
> depois do texto.

### 6.4 Pausar, retomar e parar

- Para **pausar** a gravação por um momento (por exemplo, durante um exame físico em silêncio),
  aperte a tecla de **espaço**. A tela mostra **"⏸ Pausado"**. Para **retomar**, aperte **espaço**
  de novo.
- Para **encerrar** a gravação de vez, clique no botão **⏹ Parar** (vermelho). (Atalho: **Ctrl+T**.)
  A consulta é então finalizada e fica salva com segurança.

### 6.5 Salvar e exportar a consulta

"Exportar" é gerar um arquivo com o texto da consulta, para você guardar ou usar fora do programa.

> 💡 **Em palavras simples: o que é "exportar"?**
> Exportar é tirar o conteúdo de dentro do programa e salvá-lo em um arquivo separado, que você pode
> abrir em outros lugares (como num editor de texto, ou anexar a um prontuário). É como tirar uma
> cópia para levar.

Passo a passo para salvar em arquivo:

1. Na área **"Exportar"**, escolha o **formato** clicando em uma das opções (são "bolinhas" de
   escolha única):
   - **TXT**: texto simples, abre em qualquer lugar. **A opção mais fácil, se você está na dúvida.**
   - **PDF**: documento bonito, igual aos que você imprime ou envia por e-mail.
   - **MD** (Markdown): texto com formatação leve, útil para alguns sistemas.
   - **SRT**: formato de legenda, com tempos (mais usado para vídeos).
   - **JSON**: formato para sistemas técnicos (provavelmente você não vai precisar dele).
2. Clique no botão **💾 Salvar**. (Atalho: **Ctrl+S**.)
3. Vai aparecer um **aviso de privacidade** lembrando que o arquivo conterá dados da consulta em texto
   legível. Leia, e se concordar, confirme em **OK**. (Há uma caixinha "Não mostrar novamente" se
   você não quiser ver esse aviso toda vez.)
4. O programa salva o arquivo e mostra **onde** ele foi guardado (por exemplo, na pasta "Documentos").
   Anote ou memorize esse caminho.

Para apenas **copiar** o texto (em vez de salvar arquivo):

1. Clique no botão **📋 Copiar**. (Atalho: **Ctrl+C**.)
2. Vai aparecer um aviso parecido, lembrando que são dados sensíveis. Confirme em **Copiar**.
3. Agora o texto está na "área de transferência" e você pode **colar** onde quiser (no prontuário,
   num documento etc.) usando **Ctrl+V**.

> 💡 **Em palavras simples: o que é "área de transferência" (clipboard)?**
> É uma "memória temporária" do computador onde fica o que você copia. Quando você copia (Ctrl+C) e
> depois cola (Ctrl+V) em outro lugar, é dessa memória que o conteúdo sai. Por segurança, o programa
> limpa esse conteúdo sensível automaticamente após um tempo curto.

### 6.6 Recursos extras úteis

Estes recursos são opcionais, mas podem ajudar:

- **Modo privacidade / Stealth (Ctrl+P):** **desfoca** (embaça) o texto na tela, para ninguém
  que passe atrás de você conseguir ler. Aperte de novo para voltar ao normal. Útil em consultórios
  com circulação de pessoas.

  > 💡 **Em palavras simples: o que é "desfocar / blur"?**
  > É deixar o texto borrado de propósito, como uma foto fora de foco, para que não dê para ler de
  > relance. O conteúdo continua lá; só fica visualmente protegido.

- **Dicionário de termos (Ctrl+D):** permite ensinar ao programa **siglas** (por exemplo, "PA" =
  "pressão arterial") e nomes de **medicamentos**, para ele escrever certo. Depois de adicionar um
  termo, comece uma nova gravação para que ele passe a valer.

- **Mini-painel:** reduz o programa a uma janelinha pequena e flutuante, para ocupar menos espaço na
  tela durante a consulta. Há um botão para voltar ao tamanho normal.

- **Histórico de consultas:** na lateral, a lista de consultas anteriores. Clique numa delas para
  reabri-la (com a gravação parada).

- **Recuperação automática:** se o computador desligar ou o programa fechar do nada no meio de uma
  consulta, na próxima vez que abrir ele pergunta se você quer **retomar** a sessão interrompida.
  Assim você não perde o que já tinha sido transcrito.

---

## 7. Onde ficam meus dados e como são protegidos

Resumo direto, sem termos complicados:

- **Tudo fica no seu computador.** Nada é enviado para a internet ou para outras empresas.
- **Cada consulta é guardada embaralhada (criptografada)** em um banco de dados dentro da máquina.
  Sem a chave certa, ninguém lê o conteúdo.

  > 💡 **Em palavras simples: o que é um "banco de dados"?**
  > É como um arquivo bem organizado, em formato de tabela, onde o programa guarda as informações de
  > forma estruturada, parecido com uma planilha trancada a chave. Você não precisa abri-lo
  > diretamente; o próprio programa cuida disso.

- **A "chave" que abre os dados** fica guardada num cofre do sistema operacional, **separada** dos
  arquivos da consulta. Guardar a chave junto com o que ela protege seria como deixar a chave do cofre
  colada no cofre; por isso ela fica separada.
- **Os arquivos têm acesso restrito** ao dono do computador (a sua conta de usuário). Outras contas na
  mesma máquina não conseguem ler.
- **Os arquivos de áudio não ficam gravados em claro** no disco durante o uso normal: o som é
  processado na memória e descartado.
- **Apagar é apagar de verdade.** Quando você remove uma consulta, o programa **sobrescreve** o
  conteúdo antes de excluir, para que não fique resíduo recuperável no disco.

  > 💡 **Em palavras simples: por que "sobrescrever" antes de apagar?**
  > Normalmente, quando você apaga um arquivo, ele some da lista mas pedaços podem ficar "escondidos"
  > no disco e ser recuperados por programas especiais. Sobrescrever é passar por cima com dados
  > zerados primeiro, como rabiscar um papel inteiro de preto antes de jogá-lo fora, para ninguém
  > conseguir ler o que estava escrito.

- **Quando você exporta um arquivo (TXT, PDF etc.), aí sim ele fica legível**, afinal, é para você
  usar. Por isso, **você é responsável** por guardar esses arquivos exportados em local seguro.

---

## 8. Perguntas frequentes e "deu problema?"

**O texto está saindo com muitos erros. O que faço?**
- Fale mais devagar e mais claro, com o microfone mais perto.
- Reduza o barulho de fundo (feche janelas, desligue ventilador/ar barulhento).
- Considere usar um **modelo** mais preciso na configuração (os modelos maiores erram menos, mas
  pedem um computador mais forte). Veja a [Seção 5.3](#53-tela-3-escolher-o-modelo-de-transcrição).

**O programa não está ouvindo nada / a barra de áudio não se mexe.**
- Confirme que o microfone certo está escolhido (na configuração de áudio).
- Verifique se o microfone está conectado e ligado.
- Pode ser questão de **permissão de microfone** no computador; peça ajuda à pessoa de TI.

**As falas estão sendo atribuídas à pessoa errada (médico/paciente trocados).**
- Faça a **calibração da sua voz** (DoctorLock), explicada na [Seção 6.1](#61-ensinar-o-programa-a-reconhecer-a-sua-voz-uma-vez-só).
- Evite que duas pessoas falem ao mesmo tempo.
- Você sempre pode **renomear** os falantes manualmente na lista lateral.

**O download do modelo travou ou deu erro.**
- Confirme que o computador está conectado à internet (necessário **só** nesse passo de configuração).
- Tente clicar em baixar novamente.
- Se persistir, chame a pessoa de TI.

**Apareceu uma mensagem dizendo que algo deu errado / "modo degradado".**
- Em alguns casos o "cofre" de chaves do sistema pode estar indisponível e o programa avisa que está
  funcionando com limitações. Anote a mensagem que apareceu e chame o suporte técnico.

**Fechei o programa sem querer no meio da consulta. Perdi tudo?**
- Provavelmente não. Ao reabrir, o programa pergunta se você quer **retomar a sessão interrompida**.
  Escolha **"Retomar Sessão"** para recuperar o que já tinha sido transcrito.

**Preciso de internet para usar todo dia?**
- **Não.** Só na primeira configuração, para baixar os modelos. Depois disso, funciona offline.

**Onde foi parar o arquivo que eu exportei?**
- Logo após salvar, o programa mostra **o caminho da pasta** onde o arquivo foi guardado (em geral a
  pasta "Documentos" ou a "Área de trabalho", conforme a configuração). Procure por um arquivo com
  nome começando em "Transcricao_" seguido da data e hora.

**Quando chamar o suporte técnico?**
- Quando a instalação inicial precisar ser feita ou refeita.
- Quando aparecerem mensagens de erro que você não entende, especialmente sobre "chave", "cofre",
  "keyring" ou "modo degradado".
- Quando o microfone não funcionar mesmo depois de você ter testado tudo nesta seção.
- Quando você quiser ajuda para escolher um modelo melhor para a sua máquina.

> 💡 **Lembrete final:** você não vai quebrar nada explorando o programa. Clicar nos botões, abrir
> menus e ler as telas é seguro. Aprender leva alguns dias de uso, e isso é normal. Vá com calma.

---

## 9. Dicionário de palavras técnicas

Cada termo abaixo aparece neste guia. Aqui está cada um explicado em uma frase simples.

- **Área de transferência (clipboard):** memória temporária do computador onde fica o que você copia
  com Ctrl+C, para colar depois com Ctrl+V.
- **Assistente / Wizard:** guia passo a passo na tela, com botões de avançar e voltar, que te leva
  pela configuração até o fim.
- **Atalho de teclado:** combinação de teclas (como Ctrl+R) que faz a mesma coisa que clicar num botão.
- **Backup / recuperação:** cópia de segurança que o programa guarda automaticamente para você não
  perder a consulta se algo der errado.
- **Banco de dados:** arquivo organizado em tabelas, como uma planilha trancada, onde o programa
  guarda as informações.
- **Barra de nível (de áudio):** indicador que sobe e desce mostrando o quanto o microfone está
  captando a sua voz.
- **Barra de progresso:** barrinha que enche da esquerda para a direita mostrando quanto de uma tarefa
  já foi feita (como um download).
- **Blur / desfoque (modo Stealth):** deixar o texto borrado de propósito para ninguém ler por cima
  do seu ombro.
- **Caixinha de marcar (checkbox):** quadradinho que você clica para ligar/desligar uma opção; com "✓"
  está ligada.
- **Calibrar:** ajustar o programa para a sua situação específica (aqui, ensinar a sua voz uma vez só).
- **Código-fonte:** a "receita" escrita do programa, que precisa ser preparada (compilada) antes de
  virar um aplicativo usável.
- **Compilar:** transformar o código-fonte (a receita) no programa de verdade que você abre e usa.
- **CPU:** o processador principal do computador, o "cérebro geral" que faz um pouco de tudo.
- **Criptografia:** embaralhar uma informação com um "cadeado" secreto, de modo que só quem tem a
  chave consegue ler.
- **Diarização:** descobrir quem falou em cada momento de uma gravação (separar médico e paciente).
- **Dicionário (de termos):** lista de siglas e medicamentos que você ensina ao programa para ele
  escrever certo.
- **Download:** baixar um arquivo da internet para o seu computador.
- **DoctorLock:** a tela de calibração de voz do médico, que ensina o programa a reconhecer a sua voz.
- **Engine:** palavra inglesa para "motor"; a parte do programa que faz o trabalho de entender a fala.
- **Exportar:** salvar o conteúdo da consulta em um arquivo separado para usar fora do programa.
- **GPU:** a placa de vídeo, uma peça especializada em cálculos pesados que pode deixar o programa
  mais rápido.
- **Histórico:** a lista de consultas anteriores, que você pode reabrir.
- **Inteligência artificial (IA):** programa que aprendeu a fazer uma tarefa observando muitos
  exemplos (aqui, entender fala e escrever).
- **Instalar:** colocar um programa no computador para que ele fique pronto para usar.
- **Keystore / cofre de chaves (keyring):** local protegido do sistema operacional onde a chave que
  abre seus dados fica guardada, separada dos arquivos.
- **LGPD:** Lei Geral de Proteção de Dados, a lei brasileira que protege as informações pessoais e
  de saúde.
- **Linux / KDE Plasma:** o sistema operacional (Linux) e a aparência da tela (KDE Plasma) para os
  quais este programa foi feito.
- **Microfone:** aparelho que capta o som da voz; pode ser embutido no notebook ou separado.
- **Mini-painel:** versão pequena e flutuante da janela do programa, para ocupar menos espaço na tela.
- **Modelo:** o "cérebro" já treinado da inteligência artificial, guardado em um arquivo (existem
  modelos mais leves e mais pesados).
- **Nuvem:** apelido para os computadores de outras empresas onde muitos aplicativos guardam dados;
  este programa **não** usa a nuvem.
- **Offline:** funcionando fora da internet, desconectado; o contrário de enviar dados para fora.
- **Sistema operacional:** o programa-base que faz o computador funcionar e onde os outros programas
  rodam (Windows, macOS, Linux).
- **Sobrescrever (antes de apagar):** passar por cima do conteúdo com dados zerados antes de excluir,
  para ninguém recuperar o que estava lá.
- **Transcrição:** passar para texto escrito aquilo que foi falado.
- **URL:** um endereço na internet (como o de um site); aqui só é usada em casos especiais de download.

---

*Este guia foi escrito para uso leigo. Detalhes técnicos completos estão em outros documentos do
projeto (CONTRACT.md, ARCHITECTURE.md). Em caso de dúvida que este guia não resolva, procure a pessoa
responsável pelo suporte técnico do seu consultório.*
