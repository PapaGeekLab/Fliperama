# Construit le paquet Fliperama (.pkg).
# Utilisation (dans PowerShell, depuis ce dossier) :   .\build.ps1
# Le paquet est créé dans build\out.
$Fliperama = $true
$ErrorActionPreference = 'Stop'

# --- Informations du paquet ---
$TITLE      = 'Fliperama'
$VERSION = '01.50'
$TITLE_ID   = 'FLPR00001'
$CONTENT_ID = 'IV0000-FLPR00001_00-FLIPERAMA0000000'
$DEFINES    = @(if ($Fliperama) { '-DFLIPERAMA' })
# Bibliothèques externes (cœur NES FCEUmm, miniz) : dossier « externe » à côté de ce script, ou un niveau au-dessus
$externe = if (Test-Path "$PSScriptRoot\externe") { "$PSScriptRoot\externe" } else { "$PSScriptRoot\..\externe" }
$externe = (Resolve-Path $externe).Path
$racine = Split-Path $externe -Parent
# Les chemins du PC ne doivent pas rester dans les programmes (messages d'erreur internes) : on les remplace par « src »
$DEFINES += @("-ffile-prefix-map=$racine=src", "-I$externe\miniz")
$LIBS       = '-lc','-lkernel','-lc++','-lSceVideoOut','-lSceSysmodule','-lSceFreeType','-lScePad','-lSceUserService','-lSceSystemService'

$OO   = if ($env:OO_PS4_TOOLCHAIN) { $env:OO_PS4_TOOLCHAIN } else { 'C:\OpenOrbis' }
$env:OO_PS4_TOOLCHAIN = $OO   # create-fself en a besoin
$LLVM = 'C:\Program Files\LLVM\bin'
$TOOLS = "$OO\bin\windows"
$here = $PSScriptRoot
$dossierBuild = 'build'
$obj  = Join-Path $here "$dossierBuild\obj"
$root = Join-Path $here "$dossierBuild\pkgroot"
$out  = Join-Path $here "$dossierBuild\out"

function Step($msg) { Write-Host "`n=== $msg" -ForegroundColor Cyan }
function Run($exe, [string[]]$argv) {
    & $exe @argv
    if ($LASTEXITCODE -ne 0) { throw "Echec : $exe (code $LASTEXITCODE)" }
}

Remove-Item -Recurse -Force (Join-Path $here $dossierBuild) -ErrorAction SilentlyContinue
New-Item -ItemType Directory -Force $obj, $root, $out, "$root\sce_sys\about", "$root\sce_module", "$root\assets\fonts" | Out-Null

# Un programme du PKG : compile les .cpp d'un dossier, fait l'édition des liens, puis l'exécutable signé (fself).
# Le paquet contient plusieurs programmes qui se passent la main : eboot.bin = l'interface, puis un par console
# (nes.bin, gb.bin).
# Identité « système » (PAID ...35 + authinfo, comme Dolphin et l'exemple piglet d'OpenOrbis) : nécessaire pour la
# carte graphique (OpenGL Piglet). Les programmes simples gardent l'identité ...11.
$SYS_AUTHINFO = '000000000000000000000000001C004000FF000000000080000000000000000000000000000000000000008000400040000000000000008000000000000000080040FFFF000000F000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000'
function Build-Exe($name, $srcDir, $binName, $extraLibs = @(), [switch]$Systeme) {
    Step "Programme '$name' : compilation"
    $objs = @()
    foreach ($src in Get-ChildItem "$srcDir\*.cpp") {
        $o = Join-Path $obj ("$name-" + $src.BaseName + '.o')
        Run "$LLVM\clang++.exe" (@('--target=x86_64-pc-freebsd12-elf','-fPIC','-funwind-tables','-O2',
            "-I$OO\include", "-I$OO\include\c++\v1") + $DEFINES + @('-c', $src.FullName, '-o', $o))
        $objs += $o
    }
    Step "Programme '$name' : edition des liens et $binName"
    $elf = Join-Path $obj "$name.elf"
    Run "$LLVM\ld.lld.exe" (@('-m','elf_x86_64','-pie','--script',"$OO\link.x",'--eh-frame-hdr','-o',$elf,"-L$OO\lib") + $LIBS + $extraLibs + @("$OO\lib\crt1.o") + $objs)
    $ident = if ($Systeme) { @('--paid', '0x3800000000000035', '--authinfo', $SYS_AUTHINFO) } else { @('--paid', '0x3800000000000011') }
    # noms courts, depuis le dossier obj : l'outil garde le nom d'entrée dans le programme (pas de chemin du PC)
    Push-Location $obj
    try { Run "$TOOLS\create-fself.exe" (@('-in', "$name.elf", '--out', "$name.oelf", '--eboot', "$root\$binName") + $ident) } finally { Pop-Location }
}

Build-Exe 'interface' "$here\src"    'eboot.bin' @('-lSceNet', '-lSceSsl', '-lSceHttp', '-lSceAudioOut')

# Programmes des consoles (E1) : notre frontend commun (frontend\frontend.cpp) + le cœur libretro de la console
# + libretro-common + miniz (zip, MIT). Les .o des cœurs sont gardés dans build-cache\<console> (recompilés
# seulement si la source change).
$mz = "$externe\miniz"
function Build-Coeur($id, $nom, $define, $cSources, $cxxSources, $incs, $coeurDefs) {
    Step "Programme '$id' : coeur $nom + frontend"
    $cache = Join-Path $here "build-cache\$id"
    New-Item -ItemType Directory -Force $cache | Out-Null
    $base = @("-ffile-prefix-map=$racine=src",'--target=x86_64-pc-freebsd12-elf','-fPIC','-funwind-tables','-O2','-w',"-I$OO\include") +
            ($incs | ForEach-Object { "-I$_" }) + @("-I$mz") + $coeurDefs
    $objs = @(); $n = 0
    foreach ($s in @($cSources) + @($cxxSources)) {
        $o = Join-Path $cache (($s.FullName.Substring($racine.Length + 1).Replace('\', '_').Replace('/', '_')) + '.o')
        if (-not (Test-Path $o) -or (Get-Item $o).LastWriteTime -lt $s.LastWriteTime) {
            if ($s.Extension -eq '.c') { Run "$LLVM\clang.exe" ($base + @('-c', $s.FullName, '-o', $o)) }
            else { Run "$LLVM\clang++.exe" ($base + @("-I$OO\include\c++\v1", '-c', $s.FullName, '-o', $o)) }
            $n++
        }
        $objs += $o
    }
    Write-Host "coeur : $(@($cSources).Count + @($cxxSources).Count) fichiers ($n recompiles)"
    $fo = Join-Path $obj "$id-frontend.o"
    Run "$LLVM\clang++.exe" (@('--target=x86_64-pc-freebsd12-elf','-fPIC','-funwind-tables','-O2',"-I$OO\include","-I$OO\include\c++\v1") +
        ($incs | ForEach-Object { "-I$_" }) + @("-I$mz") + $DEFINES + @($define) + @('-c',"$here\frontend\frontend.cpp",'-o',$fo))
    $elf = Join-Path $obj "$id.elf"
    # des centaines de fichiers : trop pour la ligne de commande de Windows, la liste va dans un fichier « réponse »
    $rsp = Join-Path $obj "$id-objets.rsp"
    [System.IO.File]::WriteAllLines($rsp, ($objs | ForEach-Object { '"' + ($_ -replace '\\','/') + '"' }))
    Run "$LLVM\ld.lld.exe" (@('-m','elf_x86_64','-pie','--script',"$OO\link.x",'--eh-frame-hdr','-o',$elf,"-L$OO\lib") + $LIBS + @('-lSceAudioOut',"$OO\lib\crt1.o",$fo,"@$rsp"))
    Push-Location $obj
    try { Run "$TOOLS\create-fself.exe" @('-in', "$id.elf", '--out', "$id.oelf", '--eboot', "$root\$id.bin", '--paid', '0x3800000000000011') } finally { Pop-Location }
}
$LIBRETRO_COMMON = 'compat\compat_posix_string.c','compat\compat_snprintf.c','compat\compat_strcasestr.c','compat\compat_strl.c',
    'compat\fopen_utf8.c','encodings\encoding_utf.c','file\file_path.c','file\file_path_io.c','streams\file_stream.c',
    'streams\file_stream_transforms.c','string\stdstring.c','time\rtime.c','vfs\vfs_implementation.c'

# NES : FCEUmm (GPL-2.0)
$fc = "$externe\libretro-fceumm"
if (Test-Path "$fc\src\fceu.c") {
    $src = "$fc\src"; $lc = "$src\drivers\libretro\libretro-common"
    $cs = @(Get-ChildItem "$src\boards\*.c", "$src\input\*.c") + @(
        'drivers\libretro\libretro.c','drivers\libretro\libretro_dipswitch.c','cart.c','cheat.c','crc32.c','fceu-endian.c',
        'fceu-memory.c','fceu.c','fds.c','fds_apu.c','file.c','filter.c','general.c','input.c','md5.c','nsf.c','palette.c',
        'ppu.c','sound.c','state.c','video.c','vsuni.c','ines.c','unif.c','x6502.c' | ForEach-Object { Get-Item "$src\$_" }) +
        @($LIBRETRO_COMMON | ForEach-Object { Get-Item "$lc\$_" }) + @(Get-Item "$mz\miniz.c")
    Build-Coeur 'nes' 'FCEUmm' '-DCONSOLE_NES' $cs @() @("$src\drivers\libretro", "$lc\include", $src, "$src\input", "$src\boards") @(
        '-D__LIBRETRO__','-DPATH_MAX=1024','-DFCEU_VERSION_NUMERIC=9900','-DFRONTEND_SUPPORTS_RGB888','-DLSB_FIRST','-DLOCAL_LE=1','-DHAVE_STDINT_H')
} else { Write-Host "(coeur NES absent : $fc)" -ForegroundColor Yellow }

# Game Boy / Game Boy Color : Gambatte (GPL-2.0)
$gb = "$externe\gambatte-libretro"
if (Test-Path "$gb\libgambatte\src\gambatte.cpp") {
    $g = "$gb\libgambatte\src"; $lc = "$gb\libgambatte\libretro-common"
    $cs = @('libretro\gambatte_log.c','libretro\blipper.c','libretro\cc_resampler.c' | ForEach-Object { Get-Item "$gb\libgambatte\$_" }) +
        @($LIBRETRO_COMMON | ForEach-Object { Get-Item "$lc\$_" }) + @(Get-Item "$mz\miniz.c")
    $cxx = @('bootloader.cpp','cpu.cpp','gambatte.cpp','initstate.cpp','interrupter.cpp','interruptrequester.cpp',
        'gambatte-memory.cpp','sound.cpp','statesaver.cpp','tima.cpp','video.cpp','video_libretro.cpp','mem\cartridge.cpp',
        'mem\cartridge_libretro.cpp','mem\huc3.cpp','mem\memptrs.cpp','mem\rtc.cpp','sound\channel1.cpp','sound\channel2.cpp',
        'sound\channel3.cpp','sound\channel4.cpp','sound\duty_unit.cpp','sound\envelope_unit.cpp','sound\length_counter.cpp',
        'video\ly_counter.cpp','video\lyc_irq.cpp','video\next_m0_time.cpp','video\ppu.cpp','video\sprite_mapper.cpp' |
        ForEach-Object { Get-Item "$g\$_" }) + @(Get-Item "$gb\libgambatte\libretro\libretro.cpp")
    Build-Coeur 'gb' 'Gambatte' '-DCONSOLE_GB' $cs $cxx @($g, "$gb\libgambatte\include", "$gb\common", "$gb\common\resample",
        "$gb\libgambatte\libretro", "$lc\include") @('-D__LIBRETRO__','-DHAVE_STDINT_H','-DHAVE_INTTYPES_H','-DCC_RESAMPLER_NO_HIGHPASS')
} else { Write-Host "(coeur Game Boy absent : $gb)" -ForegroundColor Yellow }

# Game Boy Advance : mGBA (MPL-2.0) ; sa partie Game Boy est compilée (son libretro.c l'exige) mais le menu
# n'y envoie que les jeux .gba (le Game Boy reste à Gambatte) ; version de la maison
# seulement tant que la licence n'est pas vérifiée pour la version publique. Sans CMake : la liste des fichiers
# reprend celle de son CMakeLists.txt (BUILD_LIBRETRO, MINIMAL_CORE=2, système POSIX).
$mg = "$externe\mgba-libretro"
if ((-not $Fliperama) -and (Test-Path "$mg\src\platform\libretro\libretro.c")) {
    $ms = "$mg\src"
    $fichierVersionC = Join-Path $here 'build-cache\gba\version.c'   # fichier que CMake fabrique d'habitude
    if (-not (Test-Path $fichierVersionC)) {
        New-Item -ItemType Directory -Force (Split-Path $fichierVersionC) | Out-Null
        $commit = (git -C $mg rev-parse HEAD 2>$null); if (-not $commit) { $commit = 'inconnu' }
        [System.IO.File]::WriteAllText($fichierVersionC, "#include <mgba/core/version.h>`nMGBA_EXPORT const char* const gitCommit = `"$commit`";`n" +
            "MGBA_EXPORT const char* const gitCommitShort = `"$($commit.Substring(0, [math]::Min(7, $commit.Length)))`";`n" +
            "MGBA_EXPORT const char* const gitBranch = `"master`";`nMGBA_EXPORT const int gitRevision = -1;`n" +
            "MGBA_EXPORT const char* const binaryName = `"mgba`";`nMGBA_EXPORT const char* const projectName = `"mGBA`";`n" +
            "MGBA_EXPORT const char* const projectVersion = `"0.11-$($commit.Substring(0, [math]::Min(7, $commit.Length)))`";`n")
    }
    $cs = @(
        'arm\arm.c','arm\decoder-arm.c','arm\decoder.c','arm\decoder-thumb.c','arm\isa-arm.c','arm\isa-thumb.c',
        'core\bitmap-cache.c','core\cache-set.c','core\cheats.c','core\config.c','core\core.c','core\directories.c',
        'core\interface.c','core\lockstep.c','core\log.c','core\map-cache.c','core\serialize.c','core\sync.c',
        'core\thread.c','core\tile-cache.c','core\timing.c',
        'gb\audio.c','gb\cheats.c','gb\core.c','gb\gb.c','gb\input.c','gb\io.c','gb\mbc.c','gb\mbc\huc-3.c',
        'gb\mbc\licensed.c','gb\mbc\mbc.c','gb\mbc\pocket-cam.c','gb\mbc\tama5.c','gb\mbc\unlicensed.c',
        'gb\memory.c','gb\overrides.c','gb\serialize.c','gb\renderers\cache-set.c','gb\renderers\software.c',
        'gb\sio.c','gb\timer.c','gb\video.c','sm83\decoder.c','sm83\isa-sm83.c','sm83\sm83.c',
        'gba\audio.c','gba\bios.c','gba\cart\ereader.c','gba\cart\gpio.c','gba\cart\matrix.c',
        'gba\cart\unlicensed.c','gba\cart\vfame.c','gba\cheats.c','gba\cheats\codebreaker.c','gba\cheats\gameshark.c',
        'gba\cheats\parv3.c','gba\core.c','gba\dma.c','gba\gba.c','gba\hle-bios.c','gba\input.c','gba\io.c',
        'gba\memory.c','gba\overrides.c','gba\renderers\cache-set.c','gba\renderers\common.c','gba\renderers\gl.c',
        'gba\renderers\software-bg.c','gba\renderers\software-mode0.c','gba\renderers\software-obj.c',
        'gba\renderers\video-software.c','gba\savedata.c','gba\serialize.c','gba\sharkport.c','gba\sio.c',
        'gba\sio\gbp.c','gba\timer.c','gba\video.c',
        'util\circle-buffer.c','util\configuration.c','util\crc32.c','util\formatting.c','util\gbk-table.c',
        'util\hash.c','util\md5.c','util\sha1.c','util\string.c','util\table.c','util\vector.c','util\vfs.c',
        'util\audio-buffer.c','util\convolve.c','util\elf-read.c','util\geometry.c','util\image.c',
        'util\image\export.c','util\image\font.c','util\image\png-io.c','util\patch.c','util\patch-fast.c',
        'util\patch-ips.c','util\patch-ups.c','util\ring-fifo.c','util\sfo.c','util\text-codec.c',
        'util\vfs\vfs-mem.c','util\vfs\vfs-fifo.c','util\vfs\vfs-fd.c','util\vfs\vfs-dirent.c',
        'platform\posix\memory.c','third-party\inih\ini.c',
        'platform\libretro\libretro.c','platform\libretro\libretro-audio.c','platform\libretro\libretro-vfs.c' |
        ForEach-Object { Get-Item "$ms\$_" }) + @(Get-Item $fichierVersionC) + @(Get-Item "$mz\miniz.c")
    Build-Coeur 'gba' 'mGBA' '-DCONSOLE_GBA' $cs @() @("$mg\include", $ms, "$ms\platform\libretro") @(
        '-D__LIBRETRO__','-D_GNU_SOURCE','-DCOLOR_16_BIT','-DCOLOR_5_6_5','-DDISABLE_THREADING','-DMGBA_STANDALONE',
        '-DENABLE_VFS_FD','-DENABLE_VFS','-DENABLE_DIRECTORIES','-DMINIMAL_CORE=2','-DM_CORE_GBA','-DM_CORE_GB','-DHAVE_STRDUP',
        '-DHAVE_STRNDUP','-DHAVE_LOCALTIME_R','-DHAVE_LOCALE','-DHAVE_STRTOF_L','-DHAVE_STRLCPY','-DM_PI=3.14159265358979323846','-std=gnu11')
} elseif (-not $Fliperama) { Write-Host "(coeur Game Boy Advance absent : $mg)" -ForegroundColor Yellow }

Step 'Fichiers du paquet (icone, police, modules)'
$sceSys = "$here\sce_sys"
Copy-Item "$sceSys\*" "$root\sce_sys\" -Recurse -Force
Copy-Item "$OO\samples\hello_world\sce_sys\about\right.sprx" "$root\sce_sys\about\"
Copy-Item "$OO\samples\hello_world\sce_module\*.prx" "$root\sce_module\"
Copy-Item "$here\assets\fonts\*" "$root\assets\fonts\"
# Base d'empreintes et d'infos libretro (CC-BY-SA, voir db\SOURCES.txt)
Copy-Item "$here\db" "$root\db" -Recurse

Step 'Creation de param.sfo'
Push-Location $root
try {
    $sfo = 'sce_sys/param.sfo'
    Run "$TOOLS\PkgTool.Core.exe" @('sfo_new', $sfo)
    $entries = @(
        @('APP_TYPE','Integer','4','1'), @('APP_VER','Utf8','8',$VERSION), @('ATTRIBUTE','Integer','4','0'),
        @('CATEGORY','Utf8','4','gd'), @('CONTENT_ID','Utf8','48',$CONTENT_ID), @('DOWNLOAD_DATA_SIZE','Integer','4','0'),
        @('SYSTEM_VER','Integer','4','0'), @('TITLE','Utf8','128',$TITLE), @('TITLE_ID','Utf8','12',$TITLE_ID),
        @('VERSION','Utf8','8',$VERSION))
    foreach ($e in $entries) {
        Run "$TOOLS\PkgTool.Core.exe" @('sfo_setentry', $sfo, $e[0], '--type', $e[1], '--maxsize', $e[2], '--value', $e[3])
    }

    Step 'Creation du PKG'
    # Description du paquet (gp4) écrite ici, sans passer par create-gp4 (limite de longueur de la ligne de commande).
    $files = Get-ChildItem -Recurse -File . | Where-Object { $_.Name -ne 'pkg.gp4' } |
        ForEach-Object { $_.FullName.Substring((Get-Location).Path.Length + 1).Replace('\', '/') } | Sort-Object
    $esc = { param($s) [System.Security.SecurityElement]::Escape($s) }
    function DirXml($path, $indent) {
        $xml = ''
        foreach ($d in (Get-ChildItem -Directory -LiteralPath $path | Sort-Object Name)) {
            $inner = DirXml $d.FullName ($indent + "`t")
            $n = & $esc $d.Name
            if ($inner) { $xml += "$indent<dir targ_name=`"$n`">`n$inner$indent</dir>`n" }
            else        { $xml += "$indent<dir targ_name=`"$n`"></dir>`n" }
        }
        return $xml
    }
    $sb = New-Object System.Text.StringBuilder
    [void]$sb.Append("<?xml version=`"1.0`"?>`n<psproject xmlns:xsd=`"http://www.w3.org/2001/XMLSchema`" xmlns:xsi=`"http://www.w3.org/2001/XMLSchema-instance`" fmt=`"gp4`" version=`"1000`">`n")
    [void]$sb.Append("`t<volume>`n`t`t<volume_type>pkg_ps4_app</volume_type>`n`t`t<volume_id>PS4VOLUME</volume_id>`n")
    [void]$sb.Append("`t`t<volume_ts>$(Get-Date -Format 'yyyy-MM-dd HH:mm:ss')</volume_ts>`n")
    [void]$sb.Append("`t`t<package content_id=`"$CONTENT_ID`" passcode=`"00000000000000000000000000000000`" storage_type=`"digital50`" app_type=`"full`" />`n")
    [void]$sb.Append("`t`t<chunk_info chunk_count=`"1`" scenario_count=`"1`">`n`t`t`t<chunks>`n`t`t`t`t<chunk id=`"0`" layer_no=`"0`" label=`"Chunk #0`" />`n`t`t`t</chunks>`n")
    [void]$sb.Append("`t`t`t<scenarios default_id=`"0`">`n`t`t`t`t<scenario id=`"0`" type=`"sp`" initial_chunk_count=`"1`" label=`"Scenario #0`">0</scenario>`n`t`t`t</scenarios>`n`t`t</chunk_info>`n`t</volume>`n")
    [void]$sb.Append("`t<files img_no=`"0`">`n")
    foreach ($f in $files) { $e = & $esc $f; [void]$sb.Append("`t`t<file targ_path=`"$e`" orig_path=`"$e`" />`n") }
    [void]$sb.Append("`t</files>`n`t<rootdir>`n")
    [void]$sb.Append((DirXml (Get-Location).Path "`t`t"))
    [void]$sb.Append("`t</rootdir>`n</psproject>`n")
    [System.IO.File]::WriteAllText((Join-Path (Get-Location).Path 'pkg.gp4'), $sb.ToString(), (New-Object System.Text.UTF8Encoding $false))
    Write-Host "$($files.Count) fichiers dans le paquet"
    Run "$TOOLS\PkgTool.Core.exe" @('pkg_build','pkg.gp4', $out)
} finally { Pop-Location }

$pkg = Get-ChildItem "$out\*.pkg" | Select-Object -First 1
Write-Host "`nPKG pret : $($pkg.FullName)  ($([math]::Round($pkg.Length/1MB,1)) Mo)" -ForegroundColor Green
