<!-- description: jabu/image: abrir PNG, JPG, BMP e GIF, ler e mudar pixels, redimensionar, girar, filtros, metadados EXIF e PNG menor, sem instalar nada. -->
# jabu/image: abrir, mudar e salvar imagens

```
import jabu/image
```

Abre PNG, JPG, BMP, GIF (o primeiro quadro), TGA e PNM, e salva em PNG, JPG e BMP. Vem dentro da Jabu, então não precisa instalar nada, e só entra no seu programa se você der `import`.

## Abrindo uma imagem

```jabu
import jabu/image

fn main() {
    let foto = image.load("foto.png") catch e {
        print(e)
        return
    }
    print("{foto.width} x {foto.height}")

    let cor = foto.pixel(0, 0)
    print("vermelho {cor.r}, verde {cor.g}, azul {cor.b}")
    print(cor.hex())
}
```

O `(0, 0)` é o canto de cima à esquerda. Cada cor é um `image.Color` com `r`, `g`, `b` e `a` (o quanto ela é opaca), de 0 a 255. Fora da imagem, `pixel` dá uma cor transparente em vez de quebrar.

## Cores

| Função | O que faz |
|---|---|
| `image.rgb(r, g, b)` | uma cor a partir de vermelho, verde e azul |
| `image.from_hex("#ff8800")` | uma cor a partir do hex, ou `none` se não for cor. Aceita `"#f80"` também |
| `cor.hex()` | a cor como `"#ff8800"` (com mais dois dígitos se não for opaca) |
| `foto.average()` | a cor média da imagem inteira |

## Mudando o tamanho

```jabu
import jabu/image

fn main() {
    let foto = image.load("foto.jpg") catch e {
        print(e)
        return
    }
    foto.fit(300).save("miniatura.jpg") catch e { print(e) }
}
```

| Função | O que faz |
|---|---|
| `foto.fit(300)` | diminui até o lado maior ter no máximo 300 pixels, sem deformar |
| `foto.resize(800, 600)` | muda pra esse tamanho exato |
| `foto.crop(x, y, largura, altura)` | um pedaço da imagem |
| `foto.copy()` | uma cópia com os pixels dela |

Pra diminuir, a Jabu junta os pixels tirando a média das cores, então a miniatura fica lisa, sem serrilhado. Se quiser mais nitidez, ou for aumentar a imagem, use o Lanczos: `foto.resize(800, 600, "lanczos")`.

## Girando e espelhando

```jabu
import jabu/image

fn main() {
    let foto = image.load("foto.jpg") catch e {
        print(e)
        return
    }
    let em_pe = foto.auto_orient()        // usa o EXIF da foto pra deixar de pé
    em_pe.rotate(90).save("girada.jpg") catch e { print(e) }
    em_pe.rotate(15, image.rgb(255, 255, 255)).save("torta.jpg") catch e { print(e) }
}
```

| Função | O que faz |
|---|---|
| `foto.rotate(graus)` | gira no sentido do relógio. Com 90, 180 e 270 nenhum pixel muda; com outro ângulo a imagem cresce e os cantos ficam transparentes (ou da cor que você passar) |
| `foto.flip()` | de ponta-cabeça |
| `foto.flop()` | espelhada, a esquerda vira a direita |
| `foto.auto_orient()` | deixa a foto de pé. Celular salva a foto deitada e só anota como ela estava, no EXIF |
| `foto.trim()` | corta a borda da cor do canto de cima à esquerda. `trim(30)` aceita tons mais diferentes |

## Juntando imagens

```jabu
import jabu/image

fn main() {
    let foto = image.load("foto.png") catch e {
        print(e)
        return
    }
    let logo = image.load("logo.png") catch e {
        print(e)
        return
    }
    foto.paste(logo.fit(80), 10, 10)
    let com_borda = foto.extend(20, 20, 20, 20, image.rgb(255, 255, 255)) catch foto
    com_borda.save("pronta.png") catch e { print(e) }
}
```

| Função | O que faz |
|---|---|
| `foto.paste(outra, x, y)` | desenha a outra por cima, com o canto dela em (x, y), respeitando a transparência. `"multiply"` escurece (bom pra sombra) e `"screen"` clareia |
| `foto.extend(cima, direita, baixo, esquerda, cor)` | uma imagem maior, com uma borda dessa cor (transparente se não passar a cor) |
| `foto.flatten()` | põe a imagem num fundo branco (ou da cor que passar), pra nada ficar transparente. É o que o JPG precisa |

## Filtros

Os filtros mudam a própria imagem e devolvem ela, então dá pra encadear sem criar outra imagem na memória: `foto.grayscale().normalize()`. Se precisar da original, faça `foto.copy()` antes. Os que podem falhar por falta de memória (`blur`, `sharpen`, `median`, `dilate`, `erode` e `convolve`) devolvem `Image ! str`.

```jabu
import jabu/image

fn main() {
    let foto = image.load("foto.jpg") catch e {
        print(e)
        return
    }
    let sepia = foto.copy().tint(image.rgb(112, 66, 20))
    sepia.save("sepia.jpg") catch e { print(e) }

    let fundo = foto.copy().blur(30) catch foto
    fundo.brightness(70).save("fundo.jpg") catch e { print(e) }
}
```

| Função | O que faz |
|---|---|
| `foto.grayscale()` | preto e branco |
| `foto.brightness(150)` | brilho em porcentagem: 100 não muda, 50 é metade |
| `foto.saturation(200)` | cor em porcentagem: 0 é cinza, 100 não muda |
| `foto.gamma(220)` | gama em porcentagem: acima de 100 clareia os tons do meio |
| `foto.hue(120)` | gira as cores na roda de cores, em graus: 120 faz o vermelho virar verde |
| `foto.negate()` | o negativo |
| `foto.normalize()` | estica as cores pro mais escuro virar preto e o mais claro branco. Bom pra foto apagada |
| `foto.tint(cor)` | pinta numa cor só, mantendo o claro e o escuro |
| `foto.channel("r")` | só um canal, em cinza: `"r"`, `"g"`, `"b"` ou `"a"` (a transparência) |
| `foto.blur(raio)` | desfoca. Demora o mesmo com qualquer raio, então `blur(40)` é tão rápido quanto `blur(2)` |
| `foto.sharpen()` | realça as bordas. `sharpen(300)` realça bastante |
| `foto.median()` | tira pontinhos de ruído e mantém as bordas. Raio de 1 a 3 |
| `foto.dilate(raio)` | aumenta as partes claras |
| `foto.erode(raio)` | aumenta as partes escuras |
| `foto.convolve(kernel)` | aplica um kernel quadrado (9 números pra 3 x 3, 25 pra 5 x 5, até 9 x 9) |

O `convolve` divide pela soma do kernel (ou por 1, se a soma der 0). Pra escolher, passe o divisor: `foto.convolve([1, 2, 1, 2, 4, 2, 1, 2, 1], 16)`.

## Informações do arquivo e EXIF

`image.info` lê o que o arquivo diz sobre si mesmo sem abrir os pixels, então é rápido até numa foto enorme.

```jabu
import jabu/image

fn main() {
    let i = image.info("foto.jpg") catch e {
        print(e)
        return
    }
    print("{i.width} x {i.height}, {i.format}, {i.bytes} bytes")
    if i.camera != "" {
        print("tirada com {i.camera} em {i.date}")
    }
    if i.gps != "" {
        print("lugar: {i.gps}")
    }
}
```

| Campo | O que tem |
|---|---|
| `width`, `height` | o tamanho, em pixels |
| `format` | `"png"`, `"jpg"`, `"gif"`, `"bmp"`, `"pnm"` ou `"tga"` |
| `alpha` | se pode ter pixels transparentes |
| `bytes` | o tamanho do arquivo |
| `orientation` | de 1 a 8, como a foto estava (1 é de pé) |
| `date` | quando a foto foi tirada, como `"2026:12:23 18:30:00"`, ou `""` |
| `camera` | como `"Apple iPhone 15"`, ou `""` |
| `gps` | latitude e longitude, como `"-23.550520, -46.633308"`, ou `""` |

O EXIF vem de JPG e de PNG. Lembre que o GPS mostra onde a pessoa estava: se for publicar a foto de outra pessoa, salve de novo com `save`, que não leva o EXIF junto.

## Imagem em memória

Pra mandar por http ou guardar sem passar por arquivo:

```jabu
import jabu/image

fn main() {
    let foto = image.load("foto.png") catch e {
        print(e)
        return
    }
    let bytes = foto.fit(256).to_bytes("jpg", 80) catch []
    print("{bytes.length} bytes")
    let de_volta = image.from_bytes(bytes) catch foto
    print(de_volta.width)
}
```

`to_bytes` aceita `"png"`, `"jpg"` e `"bmp"`. Com `colors` usa paleta, igual ao `save_png`: `foto.to_bytes("png", colors: 128)`.

## Pegando as cores de uma imagem

`foto.pixels()` dá a lista de todas as cores, linha por linha. Numa foto grande isso é uma lista enorme: diminua antes com `fit`, que pra saber as cores principais 100 pixels de lado já bastam.

```jabu
import jabu/image

fn main() {
    let foto = image.load("foto.jpg") catch e {
        print(e)
        return
    }
    // conta as cores, arredondando cada uma pra não separar tons quase iguais
    var contagem: {str: int} = {}
    for cor in foto.fit(100).pixels() {
        let perto = image.rgb(cor.r / 32 * 32, cor.g / 32 * 32, cor.b / 32 * 32).hex()
        contagem[perto] = (contagem.get(perto) ?? 0) + 1
    }
    for cor, quantas in contagem {
        if quantas > 300 {
            print("{cor}: {quantas} pixels")
        }
    }
}
```

## Desenhando e salvando

```jabu
import jabu/image

fn main() {
    let quadro = image.new(100, 100, image.rgb(255, 255, 255)) catch e {
        print(e)
        return
    }
    for i in 0 to 99 {
        quadro.set(i, i, image.rgb(122, 60, 224))
    }
    quadro.save("diagonal.png") catch e { print(e) }
}
```

O `set` muda a própria imagem, sem criar outra. Se precisar da original também, faça `foto.copy()` antes.

O `save` escolhe o formato pelo fim do nome: `.png`, `.jpg` ou `.bmp`. O JPG sai com qualidade 90. Pra escolher, use `foto.save_jpg("foto.jpg", 70)`, de 1 (arquivo pequeno) a 100 (melhor imagem).

## PNG menor

Um PNG normal guarda 4 bytes por pixel. Com `save_png` ele guarda 1, usando uma paleta de até 256 cores, e o arquivo fica bem menor. Ícone, emoji, desenho e print de tela costumam ter poucas cores, então ficam iguais. Em foto e degradê as cores são arredondadas: quanto menos cores, mais aparecem as faixas.

```jabu
import jabu/image

fn main() {
    let icone = image.load("icone.png") catch e {
        print(e)
        return
    }
    icone.fit(512).save_png("icone-menor.png") catch e { print(e) }   // até 256 cores
    icone.fit(128).save_png("emoji.png", 64) catch e { print(e) }     // até 64 cores
}
```

Quando o site reclama que a imagem passa de um tamanho (como 1 MB), diminua com `fit` e salve com `save_png`, ou em JPG com `save_jpg` se não precisar de transparência. Pra conferir antes de enviar, o campo `bytes` de `image.info("emoji.png")` dá o tamanho do arquivo.

## Tudo do jabu/image

| Função | O que faz |
|---|---|
| `image.load(caminho)` | abre a imagem |
| `image.new(largura, altura, cor)` | uma imagem nova, toda de uma cor |
| `foto.width`, `foto.height` | o tamanho, em pixels |
| `foto.pixel(x, y)` | a cor de um pixel |
| `foto.set(x, y, cor)` | pinta um pixel |
| `foto.pixels()` | todas as cores, linha por linha |
| `foto.fit(tamanho)` | diminui sem deformar |
| `foto.resize(largura, altura, filtro)` | muda pra esse tamanho, com `"box"` (o padrão) ou `"lanczos"` |
| `foto.crop(x, y, largura, altura)` | um pedaço |
| `foto.trim(tolerância)` | corta a borda de uma cor só |
| `foto.rotate(graus, fundo)` | gira |
| `foto.flip()`, `foto.flop()` | de ponta-cabeça, espelhada |
| `foto.auto_orient()` | deixa a foto de pé pelo EXIF |
| `foto.paste(outra, x, y, modo)` | desenha uma imagem por cima |
| `foto.extend(cima, direita, baixo, esquerda, cor)` | põe uma borda |
| `foto.flatten(cor)` | tira a transparência |
| `foto.grayscale()`, `negate()`, `normalize()` | preto e branco, negativo, contraste automático |
| `foto.brightness(%)`, `saturation(%)`, `gamma(%)` | brilho, cor e gama |
| `foto.hue(graus)`, `tint(cor)`, `channel(nome)` | roda de cores, uma cor só, um canal |
| `foto.blur(raio)`, `sharpen(quanto)` | desfoca, realça |
| `foto.median(raio)`, `dilate(raio)`, `erode(raio)` | tira ruído, aumenta o claro, aumenta o escuro |
| `foto.convolve(kernel, divisor)` | aplica um kernel |
| `foto.copy()` | uma cópia |
| `foto.average()` | a cor média |
| `foto.save(caminho)` | salva em PNG, JPG ou BMP |
| `foto.save_jpg(caminho, qualidade)` | salva em JPG com essa qualidade |
| `foto.save_png(caminho, cores)` | salva em PNG com paleta, bem menor |
| `foto.to_bytes(formato, qualidade, colors)` | o arquivo em memória |
| `image.from_bytes(bytes)` | abre a partir dos bytes |
| `image.info(caminho)` | tamanho, formato e EXIF, sem abrir os pixels |
| `image.rgb(r, g, b)` | uma cor |
| `image.from_hex(texto)` | uma cor a partir do hex |
| `cor.hex()` | a cor em hex |

Quem abre e salva os arquivos por dentro é o [stb_image](https://github.com/nothings/stb), de Sean Barrett, que é de domínio público.
