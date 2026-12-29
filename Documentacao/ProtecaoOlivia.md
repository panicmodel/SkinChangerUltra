# Proteção pela Olivia (OliviaShield)

A proteção do EXE é feita pelo OliviaShield, que é o protetor compatível com o
login OliviaAuth. Uma tentativa de usar VMProtect foi descartada: qualquer saída
do VMProtect (mesmo com packing, memory protection, import protection, anti-debug
e anti-VM desligados) dispara o anti-tamper da `OliviaAuth.dll`, e o servidor
recusa a licença. Olivia e VMProtect não convivem no mesmo EXE.

## Como é protegido

- `skinchanger::ui::render` é marcada com `OLIVIA_SHIELD_PROTECTED` na declaração
  (`ui.h`) e na definição (`ui.cpp`). Isso põe a função na seção `.olvprot`, que o
  Shield criptografa. Ela só roda depois da autenticação; não coloque a
  inicialização, a validação da chave ou a tela de licença nessa seção, pois
  precisam executar antes do desbloqueio.
- No SDK incluído, o `__declspec(code_seg(".olvprot"))` cria a seção de código no
  MSVC. Uma `#pragma section(".olvprot", read, execute)` anterior gerava seções de
  dados/código separadas com o mesmo nome e o aviso LNK4078; por isso ela foi
  removida do SDK, deixando uma única seção `.olvprot`.

## Fluxo

1. `build.bat` gera `build/SkinChangerCompleto.exe` e `build/SkinChangerCompleto.map`
   juntos. Sempre envie o par da mesma compilação ao Shield; recompilar muda os
   endereços do mapa.
2. O arquivo gerado por `build.bat` é a **entrada** do Shield. Só o arquivo
   devolvido pelo servidor é a **saída** protegida.
3. Configuração usada no painel da Olivia (envio de 12/11/2026):
   - Aplicativo: Skin Changer Ultra, versão 1.0.0.
   - Formato: Single protected .exe.
   - Core compression e static string hiding: habilitado.
   - VxLang anti-tamper e file integrity: Automatic (recommended), conforme a
     compatibilidade informada pelo painel para EXEs Shield V1.
   - MAP da mesma compilação.
   - Sem estratégias individuais; filtro global: `skinchanger,wWinMain,oliviauth`.
   - Transformação: Obfuscation.
4. Antes de distribuir a saída, valide: a abertura, o login com chave válida, a
   renovação da sessão e o menu após autenticar.

A proteção do EXE não criptografa os scripts Python externos. Mantenha os fontes e
o mapa na cópia de desenvolvimento. O programa também continua dependendo dos
recursos e dados da pasta de instalação.

`Testes/validate_shield_package.py` valida o pacote de overlay do Shield.
