"""Windows, E2 only. build_e2.py DATA output_directory toolchain Dependencies
The compiler, .NET SDK and dependency trees use the upstream pinned layout."""
import os,sys,subprocess
from pathlib import Path
sys.path.insert(0,str(Path(__file__).resolve().parent))
import prepare_e2,variants

def build(data,repo,tools,deps):
    prepare_e2.main(data,repo)
    os.environ['DOTNET_CLI_TELEMETRY_OPTOUT']='1'
    if (tools/'dotnet/dotnet.exe').exists():
        os.environ['DOTNET_ROOT']=str(tools/'dotnet')
        os.environ['PATH']=str(tools/'dotnet')+os.pathsep+os.environ['PATH']
    def run(*args):
        subprocess.run(list(map(str,args)),check=True,cwd=repo)
    cli=variants.REPO/'translator/src/Translator.Cli'
    run('dotnet','build',cli/'Translator.Cli.csproj','-c','Release','-nologo')
    dll=cli/'bin/Release/net8.0/Translator.Cli.dll'
    def translate(cmd,*args):
        run('dotnet',dll,cmd,'--project','projects/nsmbw/recomp-E2.yml',*args)
    meta='generated/base_translation_output.json'
    run('dotnet',dll,'translate-recursive','0x80004050','--project','projects/nsmbw/recomp-E2.yml',
        '--outdir','generated/functions','--output-metadata',meta,'--production-source-bundle',
        'generated/base_translation_sources.bin','--no-function-files','--prune-stale','--threads','6')
    translate('emit-base-manifest','--out','build/base','--functions-dir','generated/functions',
              '--translation-output-metadata',meta,'--region','E')
    translate('generate-data-init')
    translate('emit-build-shards','--base-metadata',meta,'--base-functions-dir','generated/functions',
              '--native-source-dir','runtime/src','--out','generated/build_shards')
    cmake=tools/'CMake/bin/cmake.exe'
    ninja=tools/'Ninja/ninja.exe'
    llvm=tools/'llvm-mingw/bin'
    os.environ['PATH']=os.pathsep.join(map(str,[llvm,cmake.parent,ninja.parent,Path(os.environ['WINDIR'])/'System32',os.environ['WINDIR']]))
    params=['-DCMAKE_BUILD_TYPE=Release','-DCMAKE_SYSTEM_PROCESSOR=x86_64','-DAURORA_DAWN_PROVIDER=package',
            '-DAURORA_SDL3_PROVIDER=vendor','-DCMAKE_POLICY_DEFAULT_CMP0168=NEW',
            '-DFETCHCONTENT_FULLY_DISCONNECTED=ON','-DAWK:FILEPATH=',f'-DCMAKE_MAKE_PROGRAM={ninja.as_posix()}',
            '-DMKW_TRANSLATED_COMPILE_JOBS=5','-DNSMBW_GAME_ID=SMNE01',
            f'-DMKW_CPPWINRT_INCLUDE_DIR={deps.as_posix()}/cppwinrt']
    for lang,tool in [('C','clang'),('CXX','clang++'),('RC','windres')]:
        params.append(f'-DCMAKE_{lang}_COMPILER={llvm.as_posix()}/x86_64-w64-mingw32-{tool}.exe')
    for subdir in deps.iterdir():
        if subdir.is_dir() and subdir.name not in ('cppwinrt','native_prebuilt'):
            params.append(f'-DFETCHCONTENT_SOURCE_DIR_{subdir.name.upper()}={subdir.as_posix()}')
    run(cmake,'-S','runtime','-B','build-win','-G','Ninja',*params)
    run(cmake,'--build','build-win','--target','WiiCompiled','--parallel','6')

if __name__=='__main__':
    if len(sys.argv)!=5: sys.exit(__doc__)
    build(*(Path(x).resolve() for x in sys.argv[1:]))
