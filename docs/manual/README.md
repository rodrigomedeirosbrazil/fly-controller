<p align="center">
  <img src="img/aerovolt.png" width="420" alt="AeroVolt Tec">
</p>

# Manual do FlyController

**Conteúdo:** [Introdução](#introdução) · [Operação do controlador](#operação-do-controlador) · [O Aerovolt App](#o-aerovolt-app) · [Painel de voo](#painel-de-voo) · [Configurações](#configurações)

## Introdução

O Fly Controller é um controlador eletrônico para paramotores elétricos, baseado no microcontrolador ESP32-C3. Ele lê o acelerador, comanda o ESC e aplica proteções automáticas. O acompanhamento do voo, a configuração, os registros de voo e a atualização de firmware são feitos pelo **Aerovolt App**, por Bluetooth.

**Aerovolt App:** [https://rodrigomedeirosbrazil.github.io/fly-app/](https://rodrigomedeirosbrazil.github.io/fly-app/) (mantenha a barra no final).

> **Atenção:** o app instalável (APK) existe só para **Android**: [baixe aqui](https://github.com/rodrigomedeirosbrazil/fly-app/releases). No **iPhone e iPad** não há app para instalar: use o endereço acima dentro do navegador [Bluefy](https://apps.apple.com/app/bluefy-web-ble-browser/id1492822055), gratuito na App Store. O Safari não acessa Bluetooth e não funciona. Detalhes em [O Aerovolt App](#o-aerovolt-app).

Principais funções:

- Leitura do acelerador (sensor Hall) e controle do ESC, por PWM ou CAN, conforme o modelo do controlador (XAG, Hobbywing ou T-Motor). No Hobbywing, o acelerador vai ao ESC por PWM e a telemetria (corrente, RPM e temperatura do ESC) chega pelo CAN. O controlador Hobbywing exige a placa com o divisor de tensão da bateria; placas antigas, sem o divisor, não são suportadas.
- Limitação automática de potência pela tensão da bateria e pelas temperaturas do motor e do ESC.
- Carga da bateria por contagem de corrente (coulomb counting) e, opcionalmente, integração com um BMS Bluetooth (JBD, Daly, JK ou ANT/JNFN).
- Estimativa do tempo de motor restante.
- Alertas sonoros no buzzer para calibração, armamento, falhas e redução de potência.
- Painel de voo, configuração, registros e atualização de firmware pelo Aerovolt App, via Bluetooth.

O controlador não tem mais rede Wi-Fi própria nem portal web. Tudo o que antes era feito pelo navegador em 192.168.4.1 agora é feito pelo Aerovolt App.

Este manual foi elaborado com base no firmware 2026-10-12.1 e no Aerovolt App 2026-10-12.1.

## Operação do controlador

### Ligar o sistema

1. Conecte a bateria ao controlador, respeitando a polaridade indicada no equipamento.
2. O controlador inicia sozinho e o buzzer emite um beep de partida.
3. O acelerador ainda não está calibrado. Calibre antes de armar.

### Calibrar o acelerador

A calibração define o mínimo e o máximo do curso do acelerador e precisa ser feita toda vez que o sistema é ligado.

1. Com o sistema ligado e o acelerador solto, leve o acelerador à posição máxima e mantenha por 3 segundos. O buzzer emite dois beeps curtos: o máximo foi memorizado, pode soltar.
2. Solte o acelerador e deixe em repouso por 3 segundos. O buzzer toca três beeps longos: calibração concluída.

Enquanto você não mexe no acelerador, o buzzer fica em silêncio. Se o sistema foi ligado com o acelerador apertado, solte e aperte de novo: a calibração só começa a contar depois que o acelerador passou pelo repouso.

Se você soltar o acelerador antes dos 3 segundos, aquele passo é cancelado. Basta repeti-lo.

Se o buzzer tocar o aviso (cinco beeps rápidos) durante o segundo passo, a calibração recomeça do máximo. Isso acontece quando o acelerador não voltou ao repouso. Se você continuar segurando no máximo depois dos dois beeps, eles tocam de novo: é só soltar. Aperte o acelerador até o fim por 3 segundos e depois solte por 3 segundos. Sempre aperte até o fim: um máximo parcial é aceito, mas em voo o acelerador cheio passa da faixa memorizada e o sistema desarma.

### Armar e desarmar

**Armar** libera a potência para o motor: o acelerador passa a comandar o ESC. **Desarmar** corta a potência e deixa o sistema em modo seguro.

Para armar:

1. Confirme que a calibração foi concluída.
2. Deixe o acelerador na posição mínima (0 %). O sistema não arma com o acelerador a partir de 2 % do curso.
3. Dê um toque curto no botão. Um bip confirma.
4. Em até meio segundo, aperte de novo e mantenha pressionado por 2 segundos. Um tom sobe enquanto carrega e, ao completar, o sistema arma.
5. Armado, o sistema emite bips enquanto o motor estiver parado, avisando que está pronto para acelerar.

Se você soltar o botão antes dos 2 segundos, o armamento é cancelado. Recomece pelo toque curto.

Para desarmar:

- **Com o acelerador fechado:** aperte o botão. O sistema desarma na hora.
- **Com o motor acelerado:** mantenha o botão pressionado. A potência cai até zero em 2 segundos, com um tom que desce, e o sistema desarma. Se você soltar antes, a potência volta aos poucos, também em 2 segundos, e o sistema continua armado.

Ao desarmar pelo botão, o buzzer toca a melodia de desarmado e o motor deixa de receber comando.

### Partida e redução de potência

Ao acelerar, o motor responde na hora ao acelerador. O controlador suaviza só a descida:

- **Partida no XAG:** com o motor parado, o ESC leva cerca de 1 segundo para começar a girar o motor. O controlador segura 5 % por 1,2 segundo, para o motor partir devagar, e depois vai direto para a potência pedida. Isso se repete a cada partida com o motor parado. No T-Motor e no Hobbywing não há espera.
- **Ao soltar o acelerador:** a potência cai de forma gradual, e não de uma vez: do máximo ao zero leva cerca de 1 segundo (2 segundos no XAG); de acelerações menores, proporcionalmente menos. Isso protege o ESC (principalmente o do XAG) da tensão devolvida pelo motor.
- **Ao desarmar, por qualquer motivo:** a potência também desce gradualmente até zero (até 1 segundo, 2 no XAG), inclusive nos desarmes por falha. O desarme pelo botão com o acelerador aberto continua com a rampa de 2 segundos descrita acima.

O Hobbywing já faz a partida suave no próprio ESC.

### Quando o sistema não arma

O sistema só arma com o acelerador em zero (abaixo de 2 % do curso). Se você tentar armar acelerado, ele não arma e o buzzer toca um alerta (três tons repetidos). Solte o acelerador por completo e tente de novo.

Se você tentar armar acelerado pela terceira vez, o sistema apaga a calibração. Será preciso calibrar de novo antes de armar.

### Alerta de motor parado

Com o sistema armado e o motor parado, o buzzer emite um alerta contínuo (dois tons alternados). Ele para quando você acelera ou desarma.

### Desarme automático por falha

O sistema desarma sozinho quando a leitura do acelerador ou da tensão da bateria deixa de ser confiável:

- **Acelerador com fio:** leitura fora da faixa calibrada (cabo do sensor Hall rompido ou solto) ou falha de comunicação com o ADS1115 desarma imediatamente.
- **Tensão da bateria:** se o sensor estava válido ao armar e fica inválido por 2 segundos seguidos durante o voo, o sistema desarma. Falhas mais curtas são ignoradas.

Nos dois casos o buzzer toca um alarme contínuo, mais rápido e agudo que o beep de desarme manual. Ele para quando você arma de novo, ou sozinho depois de 1 minuto. O Aerovolt App mostra o código da falha em vermelho na barra de status até o próximo armamento (veja Painel de voo). Corrija a causa antes de armar de novo.

Se o sensor de tensão já estiver inválido no momento de armar, o sistema arma, mas a proteção da bateria fica desligada durante todo o voo.

### Controle de potência pelos sensores

O controlador reduz a potência máxima com base em três fontes: tensão da bateria, temperatura do motor e temperatura do ESC. Vale o limite mais restritivo dos três. Você pode abrir o acelerador todo, mas o ESC recebe no máximo o teto permitido.

- **Bateria:** abaixo da tensão mínima configurada, a potência é reduzida progressivamente. Ao armar, o piso de potência da bateria é reajustado.
- **Motor:** o controlador trata a potência do motor em dois níveis. A **potência sustentada** é a que o motor aguenta o tempo todo sem passar da temperatura máxima configurada; ela não é configurada, o controlador a aprende durante o voo, e por isso acompanha o dia (ar quente ou altitude baixam esse nível). Tudo acima dela é um **reforço** temporário, entregue enquanto o motor tem margem de temperatura: com o motor frio, como na decolagem, o acelerador todo fica disponível por alguns segundos e depois o teto desce de forma gradual até a potência sustentada, com a temperatura cerca de 4 °C abaixo da máxima. Voar abaixo da potência sustentada esfria o motor e devolve margem para um novo reforço. Quanto mais acelerador em uso, mais cedo a redução começa; com aceleração moderada não há corte enquanto a temperatura está longe da máxima. No T-Motor (sensor dentro do motor, via CAN) o controlador mede a cada reforço a velocidade com que a temperatura sobe e segura o acelerador todo por mais tempo; com o sensor NTC externo, que mostra o aquecimento com atraso, a redução começa mais cedo. O nível aprendido é esquecido ao desligar o controlador, então a primeira aproximação do limite depois de ligar é mais cautelosa. No T-Motor, a temperatura do CAN é suavizada ao longo de alguns segundos.
  - **Piso:** mesmo com a temperatura acima da máxima, o teto do motor não desce abaixo de um piso, cerca de 60 % da potência sustentada (25 % logo depois de ligar; perto de 35 % no T-Motor e 40 % no XAG depois de aprendido). Abaixo disso o motor quase não gera calor, e parar a hélice tiraria a ventilação que o esfria. Com o sensor NTC externo é normal a leitura continuar subindo por algum tempo depois que você reduz o acelerador, e passar da máxima: é calor que já estava no motor chegando ao sensor, e não provoca corte. Se a temperatura continua subindo com o controlador já segurando a potência sustentada (ventilação obstruída, por exemplo), ele baixa aos poucos o nível aprendido, e o piso desce junto, podendo chegar a zero.
  - **Corte de emergência:** o teto do motor só vai a 0 % quando a temperatura continua subindo com o motor já no piso (5 °C a mais no T-Motor, 10 °C com o NTC), ou quando ela chega a 10 °C acima da máxima no T-Motor (15 °C com o NTC) ainda subindo com o motor acelerado. Isso indica defeito (rotor travado, rolamento, ventilação obstruída), e não uso normal. O app mostra limite por temperatura do motor com potência 0 %. A potência só volta com a temperatura cerca de 4 °C abaixo da máxima **e** o acelerador solto; se a leitura do sensor se perder depois do corte, ele continua valendo até desligar e ligar o controlador. Depois de um corte de emergência, pouse e verifique o motor antes de voar de novo.
- **ESC:** o controlador segura a temperatura cerca de 4 °C abaixo da máxima configurada do ESC enquanto você pede mais potência do que ele aguenta. O corte começa mais cedo quanto mais rápido a temperatura sobe, e não há corte preditivo com o acelerador abaixo de 20 %. Na temperatura máxima ou acima dela a potência continua caindo e pode chegar a 0 %. A temperatura vem do CAN (T-Motor e Hobbywing) ou do sensor analógico (XAG).

No motor, o teto desce no máximo 10 % por segundo e volta no máximo 5 % por segundo. No ESC, desce no máximo 10 % por segundo e volta no máximo 2 % por segundo; enquanto a temperatura do ESC está a mais de 40 °C do máximo, desce só 3 % por segundo, e depois de ativo o limite só volta a 100 % depois de 10 segundos seguidos sem cortar o acelerador. Os limites de temperatura são reiniciados a cada desarme e armamento (o nível aprendido do motor é mantido). Se o sensor deixar de dar leitura, o teto volta aos poucos e o motor nunca é cortado por isso (um corte de emergência que já estava ativo continua).

O controlador só apita enquanto está de fato cortando o acelerador, ou seja, quando você pede mais potência do que o teto permite. Se o teto da bateria ou do ESC está ativo mas o acelerador está abaixo dele, o app mostra a limitação e não há som. O teto do motor só aparece no app, no XCTrack e no registro de voo enquanto está cortando o acelerador, e por mais 10 segundos. Voando junto ao teto, o aviso se repete no máximo a cada 10 segundos.

Os limites são configurados no Aerovolt App (veja Configurações).

**ESC T-Motor recém-instalado sem temperatura no app:** o controlador configura o ESC para reportar a temperatura pelo CAN poucos segundos depois de detectá-lo, mas a configuração só vale depois que o próprio ESC é desligado e religado. Reiniciar só o Fly Controller não basta.

### Sensor de temperatura perdido

A perda de um sensor de temperatura nunca corta o motor. Sem leitura confiável do motor ou do ESC, o sistema:

- libera aos poucos o limite daquele sensor (cerca de 5 % por segundo no motor e 2 % no ESC), sem saltar para a potência total;
- depois de 2 segundos sem o sensor, toca o alarme de proteção de temperatura desligada: duas notas descendentes, uma aguda curta e uma grave longa;
- repete o alarme aos 10 s, 30 s e 60 s, e depois a cada minuto, enquanto o sensor continuar fora;
- quando todos os sensores voltam por 2 segundos seguidos, toca duas notas ascendentes curtas e a limitação volta a funcionar.

O alarme só toca com o sistema armado. Em controladores T-Motor, só a fonte configurada (CAN ou NTC) é usada para limitar: se o CAN cair, o app pode mostrar a temperatura do NTC, mas ela não limita a potência. Ao ouvir o alarme, reduza a potência e considere pousar.

### Tempo de voo restante

O controlador estima quantos minutos de motor ainda restam no ritmo atual e envia o número ao Aerovolt App, ao XCTrack e ao registro de voo, a cada 10 segundos.

- No chão, a estimativa usa o consumo de referência (de fábrica, 90 A no T-Motor, 90 A no Hobbywing e 75 A no XAG).
- Em voo, usa o consumo médio, que sobe rápido (cerca de 2 minutos) e desce devagar (cerca de 10 minutos). Na decolagem o número cai; no cruzeiro, melhora aos poucos, para nunca ficar otimista depois de um trecho leve.
- Planando com o motor parado, a média fica congelada e o número quase não muda.
- Depois de cada voo com pelo menos 3 minutos de motor e corrente medida o tempo todo, o consumo de referência é ajustado em direção à média daquele voo.
- Sem medição de corrente (XAG sem BMS, ou se a corrente cair em voo), a estimativa usa a tensão da bateria e fica aproximada. O app indica esse modo.

O número é tempo de motor ligado. Com planeios, o voo dura mais do que ele mostra.

## O Aerovolt App

O Aerovolt App é a interface do Fly Controller. Ele mostra o painel de voo e é por ele que se configura o controlador, se baixam os registros e se atualiza o firmware. A conexão é por Bluetooth, direto com o controlador. Desconectar ou fechar o app não desliga o motor.

### Onde usar

| Aparelho | Como usar |
|---|---|
| **Android** | App instalado: baixe o arquivo APK na página de versões do Aerovolt App e instale. Também funciona pelo navegador Chrome. |
| **iPhone e iPad** | Pelo navegador Bluefy, gratuito na App Store, no endereço do app web. O Safari não acessa Bluetooth e não há app instalável para iPhone. |
| **Computador** | Chrome ou Edge, no endereço do app web. |

Endereço do app web: [https://rodrigomedeirosbrazil.github.io/fly-app/](https://rodrigomedeirosbrazil.github.io/fly-app/) (mantenha a barra no final).

APK para Android: [https://github.com/rodrigomedeirosbrazil/fly-app/releases](https://github.com/rodrigomedeirosbrazil/fly-app/releases)

- **Android:** na primeira instalação, permita que o navegador ou o gerenciador de arquivos instale apps. Uma versão nova é instalada por cima da anterior, sem perder as preferências. Na primeira conexão o Android pede permissão de Bluetooth (e de localização, até o Android 11).
- **iPhone:** instale o [Bluefy](https://apps.apple.com/app/bluefy-web-ble-browser/id1492822055) e digite ou cole o endereço do app web dentro dele. Tocar no link fora do Bluefy abre o Safari, que não consegue falar com o controlador.
- **Firefox e Safari** não funcionam, em nenhum aparelho.

### Conectar ao controlador

1. Ligue o controlador.
2. Abra o Aerovolt App e toque em **Conectar**.
3. No navegador (Bluefy, Chrome ou Edge), escolha **FlyController** na lista que aparece.
4. O app mostra o andamento: Procurando o controlador…, Conectando…, Aguardando telemetria…. Quando o primeiro dado chega, abre o painel de voo.

<p align="center">
  <img src="img/01_conectar.png" width="300" alt="Tela inicial, com o botão Conectar"><br>
  <em>Figura 1: Tela inicial, com o botão Conectar</em>
</p>

<p align="center">
  <img src="img/02_procurando.png" width="300" alt="Procurando o controlador"><br>
  <em>Figura 2: Procurando o controlador</em>
</p>

Enquanto tenta, o botão vira **Cancelar**. O app continua tentando até encontrar o controlador, então você pode tocar em Conectar antes de ligá-lo.

Mensagens em vermelho indicam algo a corrigir no aparelho: **Bluetooth desligado**, **Permissão de Bluetooth negada** (com o botão Abrir Ajustes) ou **Localização desligada** (com o botão Abrir Localização, em Androids antigos).

Se aparecer "N quadros descartados" sem o painel abrir, o app está recebendo dados que não consegue ler. Desligue e ligue o controlador e conecte de novo.

No Android, quando há uma versão nova do app, a tela inicial mostra "Nova versão … toque para baixar" no rodapé.

### Diferenças da versão no navegador

- **Atualização de firmware:** a versão web não baixa o firmware do GitHub. Baixe o arquivo .bin do seu controlador (T-Motor, Hobbywing ou XAG) na [página de versões do fly-controller](https://github.com/rodrigomedeirosbrazil/fly-controller/releases) e escolha-o em Escolher arquivo .bin.
- **Registros de voo:** depois de baixar um registro, escolha Compartilhar, Salvar arquivo ou Abrir. Abrir mostra o CSV numa aba nova, de onde dá para copiar o conteúdo.
- **Sem internet no local de voo:** abra o endereço uma vez com internet e espere cerca de 30 segundos. Depois disso o Chrome abre o app mesmo sem sinal. No Bluefy isso pode não funcionar, então abra o app antes de sair de onde há sinal.
- **Orientação da tela:** a opção não existe na versão web.
- A versão web é sempre a mais recente; não há aviso de atualização.

## Painel de voo

O painel é atualizado a cada segundo e mantém a tela acesa. Os cartões ficam sempre no mesmo lugar: nenhum aviso aparece, some ou empurra o resto da tela.

<p align="center">
  <img src="img/03_painel.png" width="300" alt="Painel de voo, armado e em cruzeiro"><br>
  <em>Figura 3: Painel de voo, armado e em cruzeiro</em>
</p>

| Elemento | O que mostra |
|---|---|
| **Barra de status** | Ponto verde quando os dados estão chegando. Indicador ARMADO (vermelho) ou DESARMADO. Depois de um desarme por falha, mostra o código da falha. Toque no indicador para reconectar ou desconectar; arraste a barra para baixo para abrir os detalhes. |
| **Bateria** | Carga em %, por contagem de corrente. Traço âmbar em 10 % e vermelho em 5 %; o arco fica âmbar a partir de 10 % e vermelho a partir de 5 %. |
| **Tempo de voo** | Cronômetro do voo em minutos e segundos. Conta com o sistema armado e o motor girando. |
| **Tempo restante** | Minutos de motor estimados. Mostra "min · tensão" quando a estimativa vem só da tensão, e "indisponível" quando não há estimativa. |
| **Alerta** | NENHUM ALERTA, ou o alerta mais importante no momento, com "+N" se houver outros. Toque para ver todos. |
| **Temp motor e Temp ESC** | Escala fixa de 0 a 140 °C, com a origem da leitura (CAN ou NTC). Traço âmbar no início da redução (que não afeta mais o limitador) e vermelho na temperatura máxima. O arco fica âmbar na faixa de redução e vermelho a partir da máxima. |
| **Aceleração** | Posição do acelerador em %. Quando a potência está limitada, um traço vermelho marca o teto. |
| **Linha inferior** | Tensão, potência e RPM. Toque na tensão para alternar entre o pack (TENSÃO) e a célula (CÉLULA); toque na potência para alternar com a corrente (CORRENTE). |
| **Configurações** | Barra no rodapé que abre a gaveta. Mostra quantos alertas estão ativos. |

A linha inferior depende do controlador. No T-Motor e no Hobbywing tem três cartões (tensão, potência e RPM). No XAG com BMS, dois (tensão e potência). No XAG sem BMS, um cartão largo com a tensão do pack e a tensão por célula.

A tensão por célula é a menor célula informada pelo BMS. Sem BMS, é a tensão do pack dividida pelo número de células configurado (14 por padrão) e aparece com um til (~3,68), indicando que é cálculo e não medida.

O painel também funciona na horizontal. A escolha entre vertical, horizontal e automático fica na gaveta.

<p align="center">
  <img src="img/11_paisagem.png" width="560" alt="Painel de voo na horizontal"><br>
  <em>Figura 4: Painel de voo na horizontal</em>
</p>

### Alertas

Os alertas aparecem sempre no cartão de alerta, nunca em faixas ou janelas. A cor indica a gravidade: cinza para informação, âmbar para atenção, vermelho para perigo. Fundo vermelho indica que o motor foi desarmado por uma falha.

<p align="center">
  <img src="img/04_potencia_reduzida.png" width="300" alt="Motor quente: potência reduzida a 64 %"><br>
  <em>Figura 5: Motor quente: potência reduzida a 64 %</em>
</p>

| Alerta | Quando aparece |
|---|---|
| **MOTOR ou ESC · SUPERAQUECIDO** | Passou da temperatura máxima e a potência foi cortada. Alivie o acelerador. |
| **MOTOR ou ESC · POTÊNCIA REDUZIDA** | Está na faixa de redução e o controlador limitou a potência. |
| **MOTOR ou ESC · ACIMA DO LIMITE** | Passou do início da redução com o Controle de Energia desligado. O controlador não vai reduzir a potência sozinho. |
| **BATERIA · POTÊNCIA REDUZIDA** | A tensão está baixa e o controlador limitou a potência. |
| **POTÊNCIA · LIMITADA** | O controlador limitou a potência sem informar a causa. |
| **BATERIA · CRÍTICA** | Carga em 5 % ou menos. Pouse agora. |
| **BATERIA · BAIXA** | Carga em 10 % ou menos. Planeje o pouso. |
| **MOTOR ou ESC · SEM SENSOR, BATERIA · SEM TENSÃO** | Com o sistema desarmado, o sensor não está dando leitura válida. Confira o cabo antes de armar. |
| **ESC · SEM DADOS** | O controlador não recebe dados do ESC. Confira o cabo de dados. |
| **BATERIA · SEM BMS** | Há um BMS configurado, mas a conexão com ele caiu. |
| **BMS · CÉLULA BAIXA** | Uma célula chegou à tensão mínima por célula enquanto a diferença entre células está acima do limite configurado. |
| **BMS · DIFERENÇA ENTRE CÉLULAS** | A diferença entre a maior e a menor célula passou do limite configurado. |
| **BMS · TEMPERATURA ALTA** | A temperatura do BMS passou do limite configurado. |
| **MOTOR ou ESC · PERTO DO LIMITE** | A temperatura está a até 10 °C do início da redução. |

Os três alertas do BMS apenas avisam: eles nunca reduzem a potência nem desarmam o motor. O som toca somente com o sistema armado. Um alerta só liga ou desliga depois de 3 segundos na mesma condição, e some na hora se a conexão com o BMS cair.

O cartão mostra os alertas do BMS com o sistema armado ou desarmado; só o som depende de estar armado. Eles exigem um firmware com alertas do BMS e uma versão do app que os conheça. Com um firmware mais antigo, nenhum deles aparece.

<p align="center">
  <img src="img/21_bms_alerta.png" width="300" alt="Célula baixa no BMS"><br>
  <em>Figura 6: Célula baixa no BMS</em>
</p>

O cartão de alerta pode ficar âmbar com os mostradores ainda verdes: ele também reflete a limitação que o próprio controlador informa.

### Desarme por falha

Quando o controlador desarma por falha, o código aparece em vermelho na barra de status e o cartão de alerta fica vermelho, com o componente e o problema. Os dois ficam até o próximo armamento.

<p align="center">
  <img src="img/05_falha_desarme.png" width="300" alt="Desarme por falha do acelerador (THR ERR)"><br>
  <em>Figura 7: Desarme por falha do acelerador (THR ERR)</em>
</p>

| Código | Alerta | Causa |
|---|---|---|
| **THR ERR** | ACELERADOR · SINAL INVÁLIDO | Leitura do acelerador com fio fora da faixa calibrada ou falha do ADS1115. |
| **BATT ERR** | BATERIA · SEM TENSÃO | Sensor de tensão inválido por 2 segundos durante o voo. |

Firmwares anteriores também podiam desarmar por falha de temperatura, com os códigos MOT ERR, ESC ERR e MOT SRC. No firmware atual a perda de temperatura gera alarme, não desarme.

### Leitura ausente

Uma leitura sem valor confiável mostra um traço, nunca zero, com o motivo abaixo dele: DESATUALIZADO, INVÁLIDO ou SEM SENSOR. Potência, corrente e RPM mostram SEM DADOS quando o ESC não envia dados. O cartão continua no lugar.

<p align="center">
  <img src="img/07_sensor_ausente.png" width="300" alt="Temperatura do motor sem leitura"><br>
  <em>Figura 8: Temperatura do motor sem leitura</em>
</p>

### Perda de conexão

Se os dados param de chegar por 3 segundos, todos os valores viram traço e a barra de status mostra **RECONECTANDO** enquanto o app tenta reconectar, ou **SEM SINAL**. O app reconecta sozinho e nunca volta por conta própria para a tela inicial.

<p align="center">
  <img src="img/06_reconectando.png" width="300" alt="Conexão perdida, app reconectando"><br>
  <em>Figura 9: Conexão perdida, app reconectando</em>
</p>

Toque no indicador de status para escolher: **Reconectar** tenta de novo sem sair do painel; **Desconectar** volta para a tela inicial. Se o último dado dizia ARMADO, o app avisa. Desconectar o app não desliga o motor.

<p align="center">
  <img src="img/10_dialogo_conexao.png" width="300" alt="Toque no indicador de status: Reconectar ou Desconectar"><br>
  <em>Figura 10: Toque no indicador de status: Reconectar ou Desconectar</em>
</p>

### Gaveta

Toque na barra CONFIGURAÇÕES no rodapé, ou no cartão de alerta, para abrir a gaveta:

- **Alertas ativos:** cada alerta com uma explicação do que fazer.
- **Som do controlador:** o celular reproduz os beeps do buzzer, inclusive com o celular no silencioso, sem interromper outro app de áudio (como o vario do XCTrack). O app lembra a escolha: se você desligar, continua desligado na próxima vez que abrir.
- **Orientação da tela:** Vertical, Horizontal ou Automático (só no app instalado).
- **Configurações:** abre as configurações do controlador. Fica indisponível com a aeronave armada.

<p align="center">
  <img src="img/08_gaveta.png" width="300" alt="Gaveta: alertas, som, orientação e configurações"><br>
  <em>Figura 11: Gaveta: alertas, som, orientação e configurações</em>
</p>

### Detalhes

Arraste a barra de status para baixo, até cerca de 40 % da altura da tela, para abrir os detalhes. Os valores continuam atualizando. Volte com o botão VOLTAR AO PAINEL ou arrastando a barra de baixo para cima.

- **Bateria:** carga por contagem e por tensão, tensão, corrente, tensão por célula e sua origem, células mínima e máxima, diferença entre células, estado e leituras do BMS.
- **Motor e ESC:** temperatura, sensor e seu estado, RPM, pontos de redução e máximo.
- **Acelerador:** aceleração, leitura bruta e potência disponível.
- **Sistema:** horímetro, tempo ligado, versão do firmware, origem dos dados e quadros rejeitados.

<p align="center">
  <img src="img/09_detalhes.png" width="300" alt="Tela de detalhes"><br>
  <em>Figura 12: Tela de detalhes</em>
</p>

## Configurações

Abra pela gaveta, em Configurações, com a aeronave desarmada. O topo mostra a versão do firmware e o tipo de controlador. Enquanto a aeronave estiver armada, nada pode ser gravado.

<p align="center">
  <img src="img/12_configuracoes.png" width="300" alt="Índice de configurações"><br>
  <em>Figura 13: Índice de configurações</em>
</p>

### PIN de configuração

Ver as configurações não pede PIN. O PIN é pedido na primeira gravação e o app o guarda no celular, então não pede de novo nas próximas conexões. Se o PIN do controlador mudar (ou você conectar em outro equipamento com outro PIN), o app pede de novo. O PIN de fábrica é **0000**; troque-o em Sistema, na seção Segurança.

<p align="center">
  <img src="img/20_pin.png" width="300" alt="Pedido do PIN na primeira gravação"><br>
  <em>Figura 14: Pedido do PIN na primeira gravação</em>
</p>

| Ação | Pede PIN |
|---|---|
| **Painel de voo, alertas e detalhes** | Não |
| **Ver configurações** | Não |
| **Gravar configurações** | Sim |
| **Buscar BMS** | Sim |
| **Zerar o cronômetro de voo** | Sim |
| **Listar e baixar registros** | Não |
| **Apagar registros** | Sim |
| **Atualizar o firmware** | Sim |

O relógio do controlador é acertado pelo app automaticamente a cada conexão, com o sistema desarmado, para que os registros recebam a data do voo. Isso não pede PIN.

### Bateria e Energia

<p align="center">
  <img src="img/13_energia.png" width="300" alt="Bateria e Energia"><br>
  <em>Figura 15: Bateria e Energia</em>
</p>

| Parâmetro | Descrição | Faixa |
|---|---|---|
| **Capacidade** | 18, 34 ou 65 Ah, ou um valor personalizado. Com um BMS JBD, JK ou ANT conectado, o controlador usa a capacidade informada pelo BMS no lugar desta. | 1 a 65 Ah |
| **Número de células** | Células em série do pack. Define a porcentagem de carga pela tensão e os limites de tensão. | 10 a 26 (padrão 14) |
| **Tensão mínima** | Por célula. Abaixo dela, a potência é reduzida. O app mostra o total do pack (número de células configurado). | 2,5 a 4,5 V por célula |
| **Tensão máxima** | Por célula. Referência de bateria cheia. | 2,5 a 4,5 V por célula |
| **Ativar Controle de Energia** | Liga ou desliga a limitação de potência por tensão e temperaturas. Desligado, a potência total fica sempre disponível. | Ligado ou desligado |

A tensão mínima precisa ser menor que a máxima. Ao mudar o número de células, confira as tensões mínima e máxima por célula e o carregador: um número errado deixa a porcentagem de carga falsa e a limitação por tensão sem efeito. Depois de salvar, o controlador recalcula a carga pela tensão do pack em alguns segundos, com o motor parado. Os campos aceitam vírgula ou ponto como separador decimal.

Com um BMS JBD, JK ou ANT conectado, o controlador usa a capacidade que o BMS informa: alguns segundos depois da conexão, com o sistema desarmado, ela passa a valer para o cálculo da carga, mantendo a porcentagem atual. O valor configurado no app não é alterado e volta a valer quando não houver BMS informando a capacidade. Se o BMS informar mais de 65 Ah, vale o valor configurado. O BMS Daly não informa a capacidade, então ela continua manual.

**Calibração** (quando o controlador tem sensor de tensão):

- Mostra a leitura atual do sensor e o divisor de tensão em uso.
- Digite a tensão que o BMS mostra em Tensão de Referência do BMS. O app calcula o novo divisor; toque em Aplicar calibração.
- Restaurar padrão volta ao divisor de fábrica (disponível em firmwares que informam esse valor).

### Proteção Térmica

<p align="center">
  <img src="img/14_termica.png" width="300" alt="Proteção Térmica"><br>
  <em>Figura 16: Proteção Térmica</em>
</p>

| Parâmetro | Descrição | Faixa |
|---|---|---|
| **Motor: início da redução** | Não é mais usado pelo limitador de potência (continua gravado e validado). | 0 a 150 °C |
| **Motor: máximo** | Temperatura limite do motor: o limitador reduz a potência aos poucos para mantê-lo cerca de 4 °C abaixo dela. | 0 a 150 °C |
| **ESC: início da redução** | Não é mais usado pelo limitador de potência (continua gravado e validado). | 0 a 150 °C |
| **ESC: máximo** | Temperatura em que o ESC trabalha quando exigido: o limitador segura cerca de 4 °C abaixo dela e nunca deixa passar. | 0 a 150 °C |
| **Origem da temperatura do motor** | CAN ou NTC. Aparece só nos controladores que permitem escolher. | CAN ou NTC |

O limitador não usa mais o início da redução: só o máximo importa. Quem aumentou o máximo para compensar cortes antecipados (por exemplo 150 °C no T-Motor) deve revisá-lo de acordo com a especificação do motor. O início ainda precisa ser menor que o máximo: o app e o controlador recusam valores iguais ou invertidos. Se o controlador encontrar um par invertido gravado por um firmware antigo, ele usa os valores de fábrica para esse par.

Esses valores são os traços âmbar e vermelho dos mostradores de temperatura no painel.

### BMS

<p align="center">
  <img src="img/15_bms.png" width="300" alt="BMS configurado e conectado"><br>
  <em>Figura 17: BMS configurado e conectado</em>
</p>

| Parâmetro | Descrição |
|---|---|
| **Tipo de BMS** | Nenhum, JBD, Daly (D2 BLE), JK BMS ou ANT / JNFN. |
| **Endereço** | Endereço Bluetooth do BMS (AA:BB:CC:DD:EE:FF), escolhido pela busca ou digitado em Digitar manualmente. |
| **Diferença mínima para célula baixa** | O alerta de célula baixa só vale quando a diferença entre células passa deste valor. Padrão 100 mV, de 20 a 500 mV. |
| **Diferença máxima entre células** | Acima disto, o alerta de diferença entre células liga. Padrão 200 mV, de 50 a 1000 mV. |
| **Temperatura máxima do BMS** | Acima disto, o alerta de temperatura alta liga. Padrão 55 °C, de 30 a 80 °C. |

Os alertas do BMS só avisam: não reduzem a potência. Os limites ficam salvos no controlador.

**Feche o app do BMS antes de voar.** Todo BMS Bluetooth tem um app do fabricante, e o BMS atende um aparelho por vez: enquanto esse app estiver conectado, o controlador não recebe os dados do BMS. Encerre o app no celular (não basta deixá-lo em segundo plano) antes de ligar o controlador. Se o app ficar conectado, o controlador pode aparecer ligado ao BMS sem receber nenhum dado, e os alertas do BMS ficam desativados.

Os três limites ficam no cartão Alertas, que só aparece com um firmware que tenha os alertas do BMS. Com um firmware mais antigo, a tela mostra apenas o tipo e o endereço.

A seção Estado mostra a conexão com o BMS e, quando conectado, a tensão, a corrente, a carga, o número de células, a temperatura máxima e a diferença entre células.

**Busca:** o botão Buscar BMS só aparece quando o tipo gravado é Nenhum, porque o controlador não consegue buscar enquanto está ligado a um BMS. Para trocar de BMS, escolha Nenhum, salve e então busque. A busca leva 5 segundos; durante esse tempo o controlador não aparece para novas conexões.

<p align="center">
  <img src="img/16_bms_busca.png" width="300" alt="BMS: busca disponível sem BMS configurado"><br>
  <em>Figura 18: BMS: busca disponível sem BMS configurado</em>
</p>

Toque num resultado para preencher o endereço. Se o BMS se identificou, o tipo também é preenchido; senão, escolha o tipo na lista. Quando há muitos dispositivos, a lista mostra "Mostrando N de M".

### Sistema

<p align="center">
  <img src="img/17_sistema.png" width="300" alt="Sistema: buzzer, cronômetro e PIN"><br>
  <em>Figura 19: Sistema: buzzer, cronômetro e PIN</em>
</p>

| Parâmetro | Descrição | Padrão |
|---|---|---|
| **Volume do buzzer** | De 0 a 100 %, em passos de 5 %. Ao soltar o controle, o buzzer toca uma amostra. | 85 % |


**Cronômetro de voo:** Zerar cronômetro volta o tempo de voo do painel a 00:00. O horímetro não muda.

**Segurança:** Alterar PIN pede o PIN atual e o novo duas vezes. O PIN tem de 4 a 8 caracteres, entre letras sem acento, números e símbolos.

### Registros de voo

Lista os registros gravados no controlador, do mais recente para o mais antigo, com a data e o número do voo do dia, e o espaço ocupado na memória.

<p align="center">
  <img src="img/18_registros.png" width="300" alt="Registros de voo"><br>
  <em>Figura 20: Registros de voo</em>
</p>

- Toque no ícone de compartilhar para baixar o registro (CSV) e enviá-lo pela folha de compartilhamento do celular. No navegador, escolha Compartilhar, Salvar arquivo ou Abrir.
- Toque na lixeira para apagar um registro, ou em Apagar todos os registros.
- Com a aeronave armada, a tela fica indisponível.

### Atualização de firmware

No app para Android, a tela compara o firmware do controlador com a versão mais recente publicada no GitHub. Se houver uma mais nova, oferece baixar a imagem do tipo do seu controlador (T-Motor, Hobbywing ou XAG). Também é possível escolher um arquivo .bin.

<p align="center">
  <img src="img/19_firmware.png" width="300" alt="Firmware: nova versão disponível no GitHub"><br>
  <em>Figura 21: Firmware: nova versão disponível no GitHub</em>
</p>

1. Toque em **Baixar** (ou em **Escolher arquivo .bin**).
2. Leia o aviso. O app não tem como garantir que a imagem é do seu controlador; um arquivo errado deixa o controlador sem iniciar, e a recuperação é por cabo USB.
3. Toque em **Enviar** e aguarde. A tela mostra o progresso e o tempo restante.
4. Quando aparecer Pronto para aplicar, toque em **Aplicar e reiniciar**. O controlador reinicia com o firmware novo.

O envio só é possível com a aeronave desarmada. Se algo falhar, a tela mostra o motivo e um diagnóstico com cada passo; o firmware antigo continua funcionando. A atualização também pode ser feita por cabo USB.
