# Converts images (WebP/PNG/JPEG, anything WIC decodes) to PNG.
# Input: JSON file with [{"src": "...", "dst": "..."}]. Output: JSON lines on stdout.
param(
    [Parameter(Mandatory = $true)][string]$Lista,
    [int]$MaxLado = 512
)
$ErrorActionPreference = 'Stop'
Add-Type -AssemblyName PresentationCore
$itens = Get-Content -LiteralPath $Lista -Raw -Encoding UTF8 | ConvertFrom-Json
foreach ($item in $itens) {
    $resultado = [ordered]@{ src = $item.src; dst = $item.dst; ok = $false; erro = ''; largura = 0; altura = 0 }
    $entrada = $null; $saida = $null
    try {
        $entrada = [IO.File]::OpenRead($item.src)
        $decoder = [Windows.Media.Imaging.BitmapDecoder]::Create($entrada,
            [Windows.Media.Imaging.BitmapCreateOptions]::PreservePixelFormat,
            [Windows.Media.Imaging.BitmapCacheOption]::OnLoad)
        $frame = $decoder.Frames[0]
        $imagem = $frame
        $maior = [Math]::Max($frame.PixelWidth, $frame.PixelHeight)
        if ($maior -gt $MaxLado) {
            $escala = $MaxLado / $maior
            $imagem = New-Object Windows.Media.Imaging.TransformedBitmap($frame,
                (New-Object Windows.Media.ScaleTransform($escala, $escala)))
        }
        $encoder = New-Object Windows.Media.Imaging.PngBitmapEncoder
        $encoder.Frames.Add([Windows.Media.Imaging.BitmapFrame]::Create($imagem))
        $temporario = $item.dst + '.tmp'
        $saida = [IO.File]::Create($temporario)
        $encoder.Save($saida); $saida.Close(); $saida = $null
        Move-Item -LiteralPath $temporario -Destination $item.dst -Force
        $resultado.ok = $true
        $resultado.largura = $imagem.PixelWidth; $resultado.altura = $imagem.PixelHeight
    } catch {
        $resultado.erro = $_.Exception.Message
    } finally {
        if ($saida) { $saida.Close() }
        if ($entrada) { $entrada.Close() }
    }
    ($resultado | ConvertTo-Json -Compress)
}
