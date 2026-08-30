# Uso normal: sem parametros. O -Captura existe so para conferir o visual sem
# depender de fotografar a tela (que pega a janela errada quando ha outra coisa
# por cima): desenha a janela direto num PNG e sai.
param([string]$Captura)
# Launcher do Midnight Club: Los Angeles recompilado.
#
# Objetivo: quem baixa o projeto coloca o proprio ISO e joga. Nada de compilar,
# nada de instalar. Por isso e PowerShell + WPF, que ja vem no Windows, e o
# leitor de ISO (Xiso.cs) e compilado aqui na hora pelo compilador do sistema.
#
# O que ele faz, nesta ordem:
#   1. acha o executavel do jogo (na pasta bin do pacote ou na pasta de build)
#   2. ve se os dados do jogo ja estao extraidos
#   3. se nao estiverem, pede o ISO -- por botao ou arrastando para a janela
#   4. confere se o ISO e a versao com que o jogo foi recompilado
#   5. extrai com barra de progresso
#   6. abre o jogo

Set-StrictMode -Version 2.0
$ErrorActionPreference = 'Stop'

Add-Type -AssemblyName PresentationFramework, PresentationCore, WindowsBase, System.Xaml,
                       System.Windows.Forms

$raiz = Split-Path -Parent $PSScriptRoot
$pastaJogo = Join-Path $raiz 'game'

# O exe pode estar no pacote (bin) ou na arvore de desenvolvimento.
$candidatos = @(
    (Join-Path $raiz 'bin\mcla.exe'),
    (Join-Path $raiz 'mclarecomp\out\build\win-amd64\mcla.exe')
)
$exeJogo = $null
foreach ($c in $candidatos) { if (Test-Path -LiteralPath $c) { $exeJogo = $c; break } }

# As imagens podem estar ao lado do script (pacote) ou na raiz (repositorio).
function Achar-Arte($nome) {
    foreach ($p in @((Join-Path $PSScriptRoot $nome), (Join-Path $raiz $nome))) {
        if (Test-Path -LiteralPath $p) { return $p }
    }
    return $null
}

# Versao com que o jogo foi recompilado. Um ISO diferente tem outro default.xex,
# e o codigo recompilado nao bate com os dados -- por isso avisamos antes.
$XEX_TAMANHO = 9252864
$XEX_HASH = '2ac1e4f500e06f4267c9180a36aa1056e0303f29'

Add-Type -TypeDefinition (Get-Content -Raw -Encoding UTF8 -LiteralPath (Join-Path $PSScriptRoot 'Xiso.cs')) `
         -ReferencedAssemblies 'System.Security'

# ---------------------------------------------------------------- interface
$xaml = @'
<Window xmlns="http://schemas.microsoft.com/winfx/2006/xaml/presentation"
        xmlns:x="http://schemas.microsoft.com/winfx/2006/xaml"
        Title="Midnight Club: Los Angeles — Recomp" Height="620" Width="1000"
        WindowStartupLocation="CenterScreen" ResizeMode="CanMinimize"
        AllowDrop="True" Background="#07080B">
  <Window.Resources>
    <Style x:Key="Botao" TargetType="Button">
      <Setter Property="Foreground" Value="#16130C"/>
      <Setter Property="FontSize" Value="16"/>
      <Setter Property="FontWeight" Value="Bold"/>
      <Setter Property="Cursor" Value="Hand"/>
      <Setter Property="Template">
        <Setter.Value>
          <ControlTemplate TargetType="Button">
            <Border x:Name="fundo" CornerRadius="6" Padding="18,13">
              <Border.Background>
                <LinearGradientBrush StartPoint="0,0" EndPoint="0,1">
                  <GradientStop Color="#FFD16A" Offset="0"/>
                  <GradientStop Color="#E8B23A" Offset="1"/>
                </LinearGradientBrush>
              </Border.Background>
              <ContentPresenter HorizontalAlignment="Center" VerticalAlignment="Center"/>
            </Border>
            <ControlTemplate.Triggers>
              <Trigger Property="IsMouseOver" Value="True">
                <Setter TargetName="fundo" Property="Background" Value="#FFDD8C"/>
              </Trigger>
              <Trigger Property="IsEnabled" Value="False">
                <Setter TargetName="fundo" Property="Background" Value="#24262D"/>
                <Setter Property="Foreground" Value="#63666F"/>
                <Setter Property="Cursor" Value="Arrow"/>
              </Trigger>
            </ControlTemplate.Triggers>
          </ControlTemplate>
        </Setter.Value>
      </Setter>
    </Style>
    <Style x:Key="BotaoDiscreto" TargetType="Button" BasedOn="{StaticResource Botao}">
      <Setter Property="Foreground" Value="#E6E7EA"/>
      <Setter Property="FontSize" Value="13"/>
      <Setter Property="FontWeight" Value="Normal"/>
      <Setter Property="Template">
        <Setter.Value>
          <ControlTemplate TargetType="Button">
            <Border x:Name="fundo" CornerRadius="6" Padding="16,10" Background="#1E2129"
                    BorderBrush="#3A3D46" BorderThickness="1">
              <ContentPresenter HorizontalAlignment="Center" VerticalAlignment="Center"/>
            </Border>
            <ControlTemplate.Triggers>
              <Trigger Property="IsMouseOver" Value="True">
                <Setter TargetName="fundo" Property="Background" Value="#2A2E37"/>
                <Setter TargetName="fundo" Property="BorderBrush" Value="#E8B23A"/>
              </Trigger>
              <Trigger Property="IsEnabled" Value="False">
                <Setter Property="Foreground" Value="#5A5D66"/>
              </Trigger>
            </ControlTemplate.Triggers>
          </ControlTemplate>
        </Setter.Value>
      </Setter>
    </Style>
  </Window.Resources>

  <Grid>
    <!-- fundo: noite de LA, mais quente em baixo a direita, onde fica o carro -->
    <Grid.Background>
      <RadialGradientBrush GradientOrigin="0.78,0.9" Center="0.78,0.9"
                           RadiusX="1.0" RadiusY="1.0">
        <GradientStop Color="#2A1C0C" Offset="0"/>
        <GradientStop Color="#12131A" Offset="0.55"/>
        <GradientStop Color="#07080B" Offset="1"/>
      </RadialGradientBrush>
    </Grid.Background>

    <!-- o carro entra pela direita e sai pela borda -->
    <Image x:Name="imgCarro" HorizontalAlignment="Right" VerticalAlignment="Bottom"
           Height="372" Margin="0,0,-46,-22" Stretch="Uniform" Opacity="0.97">
      <Image.OpacityMask>
        <LinearGradientBrush StartPoint="0,0" EndPoint="1,0">
          <GradientStop Color="#00000000" Offset="0.0"/>
          <GradientStop Color="#FF000000" Offset="0.22"/>
          <GradientStop Color="#FF000000" Offset="1.0"/>
        </LinearGradientBrush>
      </Image.OpacityMask>
    </Image>

    <!-- Veu por cima do carro e por baixo do conteudo. Garante que o texto da
         esquerda continua legivel por mais clara que seja a arte. -->
    <Rectangle>
      <Rectangle.Fill>
        <LinearGradientBrush StartPoint="0,0" EndPoint="1,0">
          <GradientStop Color="#F2070810" Offset="0.00"/>
          <GradientStop Color="#E6070810" Offset="0.34"/>
          <GradientStop Color="#99070810" Offset="0.52"/>
          <GradientStop Color="#00070810" Offset="0.70"/>
        </LinearGradientBrush>
      </Rectangle.Fill>
    </Rectangle>

    <Grid Margin="46,34,46,30">
      <Grid.ColumnDefinitions>
        <ColumnDefinition Width="540"/>
        <ColumnDefinition Width="*"/>
      </Grid.ColumnDefinitions>
      <Grid.RowDefinitions>
        <RowDefinition Height="Auto"/>
        <RowDefinition Height="*"/>
        <RowDefinition Height="Auto"/>
      </Grid.RowDefinitions>

      <Image x:Name="imgLogo" Grid.Row="0" Grid.Column="0" Height="118"
             HorizontalAlignment="Left" Stretch="Uniform"/>
      <TextBlock x:Name="semLogo" Grid.Row="0" Grid.Column="0" Visibility="Collapsed"
                 Text="MIDNIGHT CLUB — LOS ANGELES" Foreground="#F2F3F5" FontSize="30"
                 FontWeight="Bold"/>

      <Border Grid.Row="1" Grid.Column="0" Margin="0,20,0,0" CornerRadius="10"
              Background="#CC12141B" BorderBrush="#2E313A" BorderThickness="1"
              Padding="26,22" VerticalAlignment="Top">
        <StackPanel>
          <TextBlock Text="DADOS DO JOGO" Foreground="#8D9099" FontSize="11"
                     FontWeight="Bold"/>
          <StackPanel Orientation="Horizontal" Margin="0,10,0,0">
            <Ellipse x:Name="luz" Width="11" Height="11" Fill="#C7523F"
                     VerticalAlignment="Center"/>
            <TextBlock x:Name="estado" Text="verificando..." Foreground="#E6E7EA"
                       FontSize="18" Margin="10,0,0,0" VerticalAlignment="Center"/>
          </StackPanel>
          <TextBlock x:Name="detalhe" Text="" Foreground="#8D9099" FontSize="12"
                     Margin="21,6,0,0" TextWrapping="Wrap"/>

          <Border x:Name="areaIso" Margin="0,20,0,0" CornerRadius="8" Background="#B31A1D25"
                  BorderBrush="#3A3D46" BorderThickness="1" Padding="20,17">
            <StackPanel>
              <TextBlock Text="Arraste o ISO do seu disco para esta janela"
                         Foreground="#C9CBD1" FontSize="14"/>
              <TextBlock Text="ou escolha o arquivo manualmente" Foreground="#7A7D86"
                         FontSize="12" Margin="0,3,0,0"/>
              <Button x:Name="btEscolher" Content="Escolher ISO..." Margin="0,14,0,0"
                      HorizontalAlignment="Left" Style="{StaticResource BotaoDiscreto}"/>
            </StackPanel>
          </Border>

          <StackPanel x:Name="areaProgresso" Margin="0,20,0,0" Visibility="Collapsed">
            <TextBlock x:Name="tituloProgresso" Text="Extraindo..." Foreground="#E6E7EA"
                       FontSize="14"/>
            <Border x:Name="trilho" Margin="0,10,0,0" CornerRadius="5" Background="#23262E"
                    Height="10">
              <Border x:Name="barra" HorizontalAlignment="Left" Width="0" CornerRadius="5">
                <Border.Background>
                  <LinearGradientBrush StartPoint="0,0" EndPoint="1,0">
                    <GradientStop Color="#E8B23A" Offset="0"/>
                    <GradientStop Color="#FFD16A" Offset="1"/>
                  </LinearGradientBrush>
                </Border.Background>
              </Border>
            </Border>
            <TextBlock x:Name="linhaProgresso" Text="" Foreground="#8D9099" FontSize="12"
                       Margin="0,8,0,0" TextTrimming="CharacterEllipsis"/>
          </StackPanel>
        </StackPanel>
      </Border>

      <StackPanel Grid.Row="2" Grid.Column="0" Margin="0,20,0,0">
        <Button x:Name="btJogar" Content="JOGAR" Width="210" HorizontalAlignment="Left"
                IsEnabled="False" Style="{StaticResource Botao}"/>
        <TextBlock x:Name="rodape" Foreground="#6E717A" FontSize="11" Margin="2,14,0,0"
                   TextWrapping="Wrap" Width="430"
                   Text="Use o seu próprio disco. Nenhum conteúdo do jogo é distribuído com este projeto."/>
      </StackPanel>
    </Grid>
  </Grid>
</Window>
'@

$janela = [Windows.Markup.XamlReader]::Parse($xaml)
foreach ($n in 'luz','estado','detalhe','areaIso','btEscolher','areaProgresso','tituloProgresso',
                'trilho','barra','linhaProgresso','btJogar','rodape','imgCarro','imgLogo',
                'semLogo') {
    Set-Variable -Name $n -Value $janela.FindName($n) -Scope Script
}

function Carregar-Imagem($caminho) {
    $bmp = New-Object Windows.Media.Imaging.BitmapImage
    $bmp.BeginInit()
    $bmp.UriSource = New-Object Uri($caminho)
    $bmp.CacheOption = 'OnLoad'
    $bmp.EndInit()
    $bmp.Freeze()
    return $bmp
}

$arteLogo = Achar-Arte 'midnight_recomp.png'
if ($arteLogo) {
    $imgLogo.Source = Carregar-Imagem $arteLogo
    $janela.Icon = $imgLogo.Source
} else {
    $imgLogo.Visibility = 'Collapsed'
    $semLogo.Visibility = 'Visible'
}
$arteCarro = Achar-Arte 'carro.png'
if ($arteCarro) { $imgCarro.Source = Carregar-Imagem $arteCarro }
else { $imgCarro.Visibility = 'Collapsed' }

# ------------------------------------------------------------------ ajudas
function Formatar-Bytes([double]$b) {
    if ($b -ge 1GB) { return ('{0:N1} GB' -f ($b / 1GB)) }
    if ($b -ge 1MB) { return ('{0:N0} MB' -f ($b / 1MB)) }
    return ('{0:N0} KB' -f ($b / 1KB))
}

function Definir-Estado($cor, $texto, $sub) {
    $script:luz.Fill = (New-Object Windows.Media.BrushConverter).ConvertFrom($cor)
    $script:estado.Text = $texto
    $script:detalhe.Text = $sub
}

function Jogo-Pronto {
    return (Test-Path -LiteralPath (Join-Path $pastaJogo 'default.xex'))
}

function Atualizar-Interface {
    if (-not $exeJogo) {
        Definir-Estado '#C7523F' 'Executável não encontrado' `
            'Falta o mcla.exe. Ele deveria estar em bin\mcla.exe, ao lado desta pasta.'
        $script:areaIso.Visibility = 'Collapsed'
        $script:btJogar.IsEnabled = $false
        return
    }
    if (Jogo-Pronto) {
        $tamanho = 0
        Get-ChildItem -LiteralPath $pastaJogo -Recurse -File -ErrorAction SilentlyContinue |
            ForEach-Object { $tamanho += $_.Length }
        Definir-Estado '#5FBF7F' 'Prontos para jogar' ('Pasta game — ' + (Formatar-Bytes $tamanho))
        $script:areaIso.Visibility = 'Collapsed'
        $script:btJogar.IsEnabled = $true
    } else {
        Definir-Estado '#E8B23A' 'Faltam os dados do jogo' `
            'Aponte o ISO do seu disco. Ele é lido uma vez e os arquivos ficam na pasta game.'
        $script:areaIso.Visibility = 'Visible'
        $script:btJogar.IsEnabled = $false
    }
}

function Espaco-Livre($caminho) {
    $unidade = [System.IO.Path]::GetPathRoot([System.IO.Path]::GetFullPath($caminho))
    return (New-Object System.IO.DriveInfo $unidade).AvailableFreeSpace
}

# --------------------------------------------------------------- extracao
$temporizador = New-Object Windows.Threading.DispatcherTimer
$temporizador.Interval = [TimeSpan]::FromMilliseconds(120)

function Comecar-Extracao($caminhoIso) {
    $script:tituloProgresso.Text = 'Verificando o ISO...'
    $script:areaProgresso.Visibility = 'Visible'
    $script:areaIso.Visibility = 'Collapsed'
    $script:btEscolher.IsEnabled = $false
    $janela.Dispatcher.Invoke([action]{}, 'Render')

    $info = [MclaLauncher.Xiso]::Inspecionar($caminhoIso)
    if (-not $info.Valido) {
        [Windows.MessageBox]::Show($info.Erro, 'ISO inválido', 'OK', 'Error') | Out-Null
        $script:areaProgresso.Visibility = 'Collapsed'
        $script:btEscolher.IsEnabled = $true
        Atualizar-Interface
        return
    }

    if ($info.TamanhoXex -ne $XEX_TAMANHO -or $info.HashXex -ne $XEX_HASH) {
        $msg = "Este ISO não é a mesma versão com que o jogo foi recompilado.`n`n" +
               "O código do jogo foi traduzido a partir de uma versão específica do disco. " +
               "Com outra, os dados não batem com o código e o jogo provavelmente vai travar " +
               "ou nem abrir.`n`nQuer tentar mesmo assim?"
        $r = [Windows.MessageBox]::Show($msg, 'Versão diferente', 'YesNo', 'Warning')
        if ($r -ne 'Yes') {
            $script:areaProgresso.Visibility = 'Collapsed'
            $script:btEscolher.IsEnabled = $true
            Atualizar-Interface
            return
        }
    }

    $livre = Espaco-Livre $raiz
    if ($livre -lt ($info.BytesTotais * 1.05)) {
        $msg = "Não há espaço suficiente.`n`nPrecisa de " + (Formatar-Bytes $info.BytesTotais) +
               " e só há " + (Formatar-Bytes $livre) + " livres."
        [Windows.MessageBox]::Show($msg, 'Espaço em disco', 'OK', 'Error') | Out-Null
        $script:areaProgresso.Visibility = 'Collapsed'
        $script:btEscolher.IsEnabled = $true
        Atualizar-Interface
        return
    }

    $script:tituloProgresso.Text = ('Extraindo ' + $info.Arquivos + ' arquivos (' +
                                    (Formatar-Bytes $info.BytesTotais) + ')')
    [MclaLauncher.Xiso]::ExtrairEmSegundoPlano($caminhoIso, $pastaJogo)
    $temporizador.Start()
}

$temporizador.Add_Tick({
    $total = [MclaLauncher.Xiso]::BytesTotais
    $feito = [MclaLauncher.Xiso]::BytesFeitos
    if ($total -gt 0) {
        $fracao = [Math]::Min(1.0, $feito / $total)
        $largura = $script:trilho.ActualWidth
        if ($largura -gt 0) { $script:barra.Width = $largura * $fracao }
        $script:linhaProgresso.Text = ('{0:N0}%  —  {1} de {2}  —  {3}' -f ($fracao * 100),
            (Formatar-Bytes $feito), (Formatar-Bytes $total), [MclaLauncher.Xiso]::ArquivoAtual)
    }
    if ([MclaLauncher.Xiso]::Terminou) {
        $temporizador.Stop()
        $erro = [MclaLauncher.Xiso]::ErroExtracao
        $script:areaProgresso.Visibility = 'Collapsed'
        $script:btEscolher.IsEnabled = $true
        if ($erro) {
            [Windows.MessageBox]::Show("A extração falhou:`n`n$erro", 'Erro', 'OK', 'Error') | Out-Null
        }
        Atualizar-Interface
    }
})

# --------------------------------------------------------------- eventos
$btEscolher.Add_Click({
    if ($this.Tag) { Comecar-Extracao $this.Tag; return }
    $dlg = New-Object System.Windows.Forms.OpenFileDialog
    $dlg.Filter = 'Imagem de disco (*.iso)|*.iso|Todos os arquivos (*.*)|*.*'
    $dlg.Title = 'Escolha o ISO do Midnight Club: Los Angeles'
    if ($dlg.ShowDialog() -eq 'OK') { Comecar-Extracao $dlg.FileName }
})

$janela.Add_Drop({
    param($remetente, $e)
    $arquivos = $e.Data.GetData([Windows.DataFormats]::FileDrop)
    if ($arquivos -and $arquivos.Length -gt 0 -and -not (Jogo-Pronto)) {
        Comecar-Extracao $arquivos[0]
    }
})
$janela.Add_DragOver({
    param($remetente, $e)
    $e.Effects = if ($e.Data.GetDataPresent([Windows.DataFormats]::FileDrop)) { 'Copy' } else { 'None' }
    $e.Handled = $true
})

$btJogar.Add_Click({
    $faltando = @()
    $pastaExe = Split-Path -Parent $exeJogo
    foreach ($d in 'msvcp140.dll', 'vcruntime140.dll') {
        # Serve tanto a copia que vai no pacote, ao lado do exe, como a do
        # sistema para quem ja tem o redistribuivel instalado.
        $temLocal = Test-Path -LiteralPath (Join-Path $pastaExe $d)
        $temSistema = Test-Path -LiteralPath (Join-Path $env:SystemRoot "System32\$d")
        if (-not $temLocal -and -not $temSistema) { $faltando += $d }
    }
    if ($faltando.Count -gt 0) {
        $msg = "Falta o pacote Visual C++ da Microsoft ($($faltando -join ', ')).`n`n" +
               'Instale o "Microsoft Visual C++ Redistributable (x64)" e tente de novo.'
        [Windows.MessageBox]::Show($msg, 'Falta um componente do Windows', 'OK', 'Error') | Out-Null
        return
    }
    Start-Process -FilePath $exeJogo -ArgumentList @('--game_data_root', $pastaJogo) `
                  -WorkingDirectory (Split-Path -Parent $exeJogo)
    $janela.Close()
})

Atualizar-Interface

# Se houver um unico ISO ao lado do launcher, ja o aponta -- o caso comum de
# quem baixou o projeto e largou o disco na mesma pasta.
if (-not (Jogo-Pronto) -and $exeJogo) {
    $isos = @(Get-ChildItem -LiteralPath $raiz -Filter '*.iso' -File -ErrorAction SilentlyContinue)
    if ($isos.Count -eq 1) {
        $detalhe.Text = 'Achei ' + $isos[0].Name + ' nesta pasta.'
        $btEscolher.Content = 'Usar este ISO'
        $btEscolher.Tag = $isos[0].FullName
    }
}

if ($Captura) {
    $janela.Width = 1000; $janela.Height = 620
    $conteudo = $janela.Content
    $conteudo.Measure((New-Object Windows.Size(984, 582)))
    $conteudo.Arrange((New-Object Windows.Rect(0, 0, 984, 582)))
    $conteudo.UpdateLayout()
    $rtb = New-Object Windows.Media.Imaging.RenderTargetBitmap(984, 582, 96, 96, 'Pbgra32')
    $rtb.Render($conteudo)
    $enc = New-Object Windows.Media.Imaging.PngBitmapEncoder
    $enc.Frames.Add([Windows.Media.Imaging.BitmapFrame]::Create($rtb))
    $fs = [System.IO.File]::Create($Captura)
    $enc.Save($fs); $fs.Close()
    exit 0
}
$janela.ShowDialog() | Out-Null
