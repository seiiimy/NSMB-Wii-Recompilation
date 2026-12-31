using Translator.Core.Analysis.Ssa;
using Translator.Core.Analysis.Representation;
using Translator.Core.Analysis;
using Translator.Core.CodeGen;
using Translator.Core.Ir;
using Translator.Core.Representation;
var gen = new CxxLinearCodeGenerator();
var types = new RepresentationEnvironment(new Dictionary<string,ValueRepresentation> {
    ["r3"]=ValueRepresentation.UInt32,["r4"]=ValueRepresentation.UInt32,
    ["r5"]=ValueRepresentation.UInt32,["r6"]=ValueRepresentation.UInt32,
    ["ctr"]=ValueRepresentation.UInt32,["saved"]=ValueRepresentation.UInt32
});
var output=new List<string>();
IrCall Call(uint addr)=>new IrCall(string.Empty,$"0x{addr:X8}", Array.Empty<IrValue>());
void Emit(uint address,string name,params IrInstruction[] body) {
    var f=new IrFunction(name,"entry",new[]{new IrBasicBlock("entry",body)});
    var result=gen.EmitWithFacts(address,new SsaTransformer().Convert(f),
        new FunctionAbiClassification(name, ValueRepresentation.Void),types,emitVdContinuations:true);
    output.Add(result.Code);
}
Emit(0x80006000,"inner",
    new IrAssign("saved",IrValue.Register("r4")),
    Call(0x80007000),
    Call(0x80007040),
    new IrBinary("r5",IrValue.Register("saved"),IrValue.Register("r3"),"add"),
    Call(0x80007010),
    new IrReturn(null));
Emit(0x80005800,"middle",new IrAssign("ctr",IrValue.Imm(0x80006000u)),new IrIndirectJump(IrValue.Register("ctr")));
Emit(0x80005000,"outer",
    new IrAssign("saved",IrValue.Register("r3")),
    Call(0x80007020),
    new IrAssign("ctr", IrValue.Imm(0x80005800u)),
    new IrIndirectCall(string.Empty,IrValue.Register("ctr"),Array.Empty<IrValue>()),
    new IrBinary("r6",IrValue.Register("saved"),IrValue.Register("r5"),"add"),
    Call(0x80007030),
    new IrReturn(null));
File.WriteAllText(args[0],string.Join("\n",output));

if(args.Length>1) {
    var image=new Translator.Core.Loading.ProgramImageBuilder().Build(
        "inputs-E2/main_patched.dol","inputs-E2/nsmbw_linked.rel",0x80768500);
    var translator=new Translator.Core.Translation.FunctionTranslator(image);
    var map=File.ReadLines("projects/nsmbw/MAP-E2.txt").Where(s=>s.Length>=9 && s[8]==' ').ToArray();
    var entries=map.Select(s=>Convert.ToUInt32(s[..8],16)).ToHashSet();
    using var w=new StreamWriter(args[1]);
    int n=0,direct=0,indirect=0;
    foreach(var line in map.Where(s=>s.Contains(" execute__")||s.Contains(" draw__")||s.Contains(" calc__")).Take(48)){
        var addr=Convert.ToUInt32(line[..8],16);
        var f=translator.Translate(addr,new Translator.Core.Translation.TranslationOptions(
            KnownFunctionEntryPoints:entries,EnableLeafInlining:false,EmitVdContinuations:true));
        w.WriteLine(f.CxxCode);
        direct+=f.CxxCode.Split("vd_frame.call(").Length-1;
        indirect+=f.CxxCode.Split("vd_frame.indirect(").Length-1;
        n++;
    }
    Console.WriteLine($"{n} E2 functions, {direct} direct + {indirect} indirect sites");
}
if(args.Length>2) {
    var image=new Translator.Core.Loading.ProgramImageBuilder().Build(
        "inputs-E2/main_patched.dol","inputs-E2/nsmbw_linked.rel",0x80768500);
    var translator=new Translator.Core.Translation.FunctionTranslator(image);
    var entries=File.ReadLines("projects/nsmbw/MAP-E2.txt").Where(s=>s.Length>=9 && s[8]==' ')
       .Select(s=>Convert.ToUInt32(s[..8],16)).ToHashSet();
    using var w=new StreamWriter(args[2]);
    int n=0,failed=0,direct=0,indirect=0,tail=0;
    foreach(var addr in entries.Order()){
        try{
            var f=translator.Translate(addr,new Translator.Core.Translation.TranslationOptions(
                KnownFunctionEntryPoints:entries,EnableLeafInlining:false,EmitVdContinuations:true));
            direct+=f.CxxCode.Split("vd_frame.call(").Length-1;
            indirect+=f.CxxCode.Split("vd_frame.indirect(").Length-1;
            tail+=f.CxxCode.Contains("InvokeIndirectJump(")?1:0;
            n++;
        }catch(Exception ex){
            failed++;
            w.WriteLine($"{addr:X8} {ex.GetType().Name} {ex.Message.Split('\n')[0].Trim()}");
        }
        if((n+failed)%2000==0){w.Flush();Console.WriteLine($"Processed {n+failed}, errors {failed}");}
    }
    Console.WriteLine($"Map {entries.Count}; emitted {n}; failed {failed}; direct {direct}; indirect {indirect}; indirect jump functions {tail}");
}