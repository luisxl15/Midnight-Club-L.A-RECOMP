// Leitor de ISO do Xbox 360 (XDVDFS / GDF) para o launcher.
//
// Existe porque a ferramenta original do projeto e um script Python, e quem
// baixa o jogo pronto nao tem Python. Isto e compilado em tempo de execucao
// pelo PowerShell (Add-Type), que usa o compilador que ja vem no Windows --
// entao nao ha nada para instalar.
//
// O ISO tem duas particoes; a de jogo comeca numa base que depende do tipo de
// disco. O descritor de volume fica no setor 32 a contar dessa base, e a
// tabela de diretorio e uma arvore binaria achatada onde cada entrada guarda o
// deslocamento dos filhos em unidades de 4 bytes.
//
// C# conservador de proposito (nada de tuplas nem `out var`): o Add-Type do
// PowerShell 5.1 compila com um perfil antigo de linguagem.

using System;
using System.Collections.Generic;
using System.IO;
using System.Security.Cryptography;
using System.Text;
using System.Threading;

namespace MclaLauncher {

public class ArquivoIso {
    public string Caminho;
    public long Setor;
    public long Tamanho;
    public bool Diretorio;
}

public class InfoIso {
    public bool Valido;
    public string Erro = "";
    public string TipoDisco = "";
    public long TamanhoXex;
    public string HashXex = "";
    public long BytesTotais;
    public int Arquivos;
}

public static class Xiso {
    const int SETOR = 2048;
    static readonly byte[] MAGIC = Encoding.ASCII.GetBytes("MICROSOFT*XBOX*MEDIA");

    // Bases conhecidas, por ordem de probabilidade.
    static readonly long[] BASES = { 0x0FD90000L, 0x00000000L, 0x02080000L, 0x18300000L };
    static readonly string[] NOMES_BASE = { "XGD2", "XGD1", "XGD3", "XGD2b" };

    // --- estado da extracao, lido pela interface enquanto ela corre --------
    public static long BytesTotais;
    public static long BytesFeitos;
    public static string ArquivoAtual = "";
    public static bool Terminou;
    public static string ErroExtracao = "";
    public static bool Cancelar;

    static bool Combina(byte[] bloco, int offset, byte[] alvo) {
        if (offset + alvo.Length > bloco.Length) return false;
        for (int i = 0; i < alvo.Length; i++) {
            if (bloco[offset + i] != alvo[i]) return false;
        }
        return true;
    }

    // Devolve {base, indiceDoNome, setorRaiz, tamanhoRaiz} ou null.
    static long[] AcharParticao(FileStream fh) {
        byte[] bloco = new byte[SETOR];
        for (int i = 0; i < BASES.Length; i++) {
            long b = BASES[i];
            if (b + 33L * SETOR > fh.Length) continue;
            fh.Seek(b + 32L * SETOR, SeekOrigin.Begin);
            if (fh.Read(bloco, 0, SETOR) < SETOR) continue;
            if (!Combina(bloco, 0, MAGIC)) continue;
            // A assinatura repete-se no fim do setor; sem isso e coincidencia.
            if (!Combina(bloco, 0x7EC, MAGIC)) continue;
            long setorRaiz = BitConverter.ToUInt32(bloco, 0x14);
            long tamanhoRaiz = BitConverter.ToUInt32(bloco, 0x18);
            return new long[] { b, i, setorRaiz, tamanhoRaiz };
        }
        return null;
    }

    static List<ArquivoIso> LerDiretorio(FileStream fh, long baseP, long setor, long tamanho,
                                         string prefixo) {
        List<ArquivoIso> saida = new List<ArquivoIso>();
        if (tamanho <= 0 || tamanho > 32 * 1024 * 1024) return saida;

        byte[] tabela = new byte[tamanho];
        fh.Seek(baseP + setor * SETOR, SeekOrigin.Begin);
        int lidos = 0;
        while (lidos < tabela.Length) {
            int n = fh.Read(tabela, lidos, tabela.Length - lidos);
            if (n <= 0) break;
            lidos += n;
        }

        // Percurso iterativo com visitados: um ISO estragado pode ter ciclos.
        Stack<int> porVer = new Stack<int>();
        HashSet<int> vistos = new HashSet<int>();
        porVer.Push(0);
        while (porVer.Count > 0) {
            int off = porVer.Pop();
            if (vistos.Contains(off)) continue;
            vistos.Add(off);
            if (off < 0 || off + 14 > tabela.Length) continue;

            int esq = BitConverter.ToUInt16(tabela, off);
            int dir = BitConverter.ToUInt16(tabela, off + 2);
            long inicio = BitConverter.ToUInt32(tabela, off + 4);
            long comp = BitConverter.ToUInt32(tabela, off + 8);
            byte atributos = tabela[off + 12];
            int tamNome = tabela[off + 13];
            int fimNome = off + 14 + tamNome;
            if (fimNome > tabela.Length) continue;

            if (esq != 0 && esq != 0xFFFF) porVer.Push(esq * 4);
            if (dir != 0 && dir != 0xFFFF) porVer.Push(dir * 4);

            if (tamNome == 0) continue;
            string nome = Encoding.GetEncoding("iso-8859-1").GetString(tabela, off + 14, tamNome);

            ArquivoIso a = new ArquivoIso();
            a.Caminho = prefixo + nome;
            a.Setor = inicio;
            a.Tamanho = comp;
            a.Diretorio = (atributos & 0x10) != 0;
            saida.Add(a);
        }
        return saida;
    }

    static void Percorrer(FileStream fh, long baseP, long setor, long tamanho, string prefixo,
                         List<ArquivoIso> saida, int profundidade) {
        if (profundidade > 24) return;
        foreach (ArquivoIso a in LerDiretorio(fh, baseP, setor, tamanho, prefixo)) {
            saida.Add(a);
            if (a.Diretorio) {
                Percorrer(fh, baseP, a.Setor, a.Tamanho, a.Caminho + "/", saida, profundidade + 1);
            }
        }
    }

    public static List<ArquivoIso> Listar(string caminhoIso) {
        List<ArquivoIso> saida = new List<ArquivoIso>();
        using (FileStream fh = new FileStream(caminhoIso, FileMode.Open, FileAccess.Read,
                                              FileShare.Read, 1 << 20)) {
            long[] p = AcharParticao(fh);
            if (p == null) return saida;
            Percorrer(fh, p[0], p[2], p[3], "", saida, 0);
        }
        return saida;
    }

    // Olha o ISO e diz se e o jogo certo, sem extrair nada.
    public static InfoIso Inspecionar(string caminhoIso) {
        InfoIso info = new InfoIso();
        try {
            using (FileStream fh = new FileStream(caminhoIso, FileMode.Open, FileAccess.Read,
                                                  FileShare.Read, 1 << 20)) {
                long[] p = AcharParticao(fh);
                if (p == null) {
                    info.Erro = "Não parece um ISO de Xbox 360 (não achei a partição de jogo).";
                    return info;
                }
                info.TipoDisco = NOMES_BASE[(int)p[1]];

                List<ArquivoIso> tudo = new List<ArquivoIso>();
                Percorrer(fh, p[0], p[2], p[3], "", tudo, 0);

                ArquivoIso xex = null;
                foreach (ArquivoIso a in tudo) {
                    if (!a.Diretorio) {
                        info.Arquivos++;
                        info.BytesTotais += a.Tamanho;
                    }
                    if (!a.Diretorio && a.Caminho.ToLowerInvariant() == "default.xex") xex = a;
                }
                if (xex == null) {
                    info.Erro = "O ISO não tem default.xex — não é um disco de jogo.";
                    return info;
                }

                info.TamanhoXex = xex.Tamanho;
                int quanto = (int)Math.Min(xex.Tamanho, 1048576L);
                byte[] cabeca = new byte[quanto];
                fh.Seek(p[0] + xex.Setor * SETOR, SeekOrigin.Begin);
                int lidos = 0;
                while (lidos < quanto) {
                    int n = fh.Read(cabeca, lidos, quanto - lidos);
                    if (n <= 0) break;
                    lidos += n;
                }
                using (SHA1 sha = SHA1.Create()) {
                    info.HashXex = BitConverter.ToString(sha.ComputeHash(cabeca))
                                       .Replace("-", "").ToLowerInvariant();
                }
                info.Valido = true;
                return info;
            }
        } catch (Exception e) {
            info.Erro = e.Message;
            return info;
        }
    }

    public static void ExtrairEmSegundoPlano(string caminhoIso, string pastaSaida) {
        BytesTotais = 0;
        BytesFeitos = 0;
        ArquivoAtual = "";
        Terminou = false;
        ErroExtracao = "";
        Cancelar = false;
        Thread t = new Thread(delegate() { Extrair(caminhoIso, pastaSaida); });
        t.IsBackground = true;
        t.Start();
    }

    static void Extrair(string caminhoIso, string pastaSaida) {
        try {
            using (FileStream fh = new FileStream(caminhoIso, FileMode.Open, FileAccess.Read,
                                                  FileShare.Read, 1 << 20)) {
                long[] p = AcharParticao(fh);
                if (p == null) throw new Exception("partição de jogo não encontrada");

                List<ArquivoIso> tudo = new List<ArquivoIso>();
                Percorrer(fh, p[0], p[2], p[3], "", tudo, 0);
                foreach (ArquivoIso a in tudo) {
                    if (!a.Diretorio) BytesTotais += a.Tamanho;
                }

                Directory.CreateDirectory(pastaSaida);
                byte[] buffer = new byte[4 << 20];
                foreach (ArquivoIso a in tudo) {
                    if (Cancelar) throw new Exception("cancelado");
                    string destino = Path.Combine(pastaSaida, a.Caminho.Replace('/', '\\'));
                    if (a.Diretorio) {
                        Directory.CreateDirectory(destino);
                        continue;
                    }
                    string pai = Path.GetDirectoryName(destino);
                    if (!string.IsNullOrEmpty(pai)) Directory.CreateDirectory(pai);
                    ArquivoAtual = a.Caminho;

                    fh.Seek(p[0] + a.Setor * SETOR, SeekOrigin.Begin);
                    using (FileStream saida = new FileStream(destino, FileMode.Create,
                                                             FileAccess.Write, FileShare.None,
                                                             1 << 20)) {
                        long falta = a.Tamanho;
                        while (falta > 0) {
                            if (Cancelar) throw new Exception("cancelado");
                            int pedaco = (int)Math.Min((long)buffer.Length, falta);
                            int n = fh.Read(buffer, 0, pedaco);
                            if (n <= 0) break;
                            saida.Write(buffer, 0, n);
                            falta -= n;
                            Interlocked.Add(ref BytesFeitos, n);
                        }
                    }
                }
            }
        } catch (Exception e) {
            ErroExtracao = e.Message;
        } finally {
            Terminou = true;
        }
    }
}

}
