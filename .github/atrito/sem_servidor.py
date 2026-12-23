"""Atrito Illustra: deixa o build seguir quando o servidor da KDE recusa a conexão.

O script de build da KDE pergunta ao servidor quais pacotes existem antes de olhar
o cache local. Aqui, se essa pergunta falhar, ele usa só os pacotes já guardados.
Se faltar algum pacote, o build para e diz qual. Com o servidor no ar, nada muda.

Uso: python sem_servidor.py caminho/para/ci-utilities/components/Package.py
"""
import sys

caminho = sys.argv[1]
linhas = open(caminho, encoding="utf8").read().split("\n")

ini = next(i for i, l in enumerate(linhas) if l.strip() == "self.remoteRegistry = gitlabServer.projects.get( gitlabPackageProject )")
fim = next(i for i, l in enumerate(linhas) if i > ini and l.strip() == "self.remotePackages.append( packageMetadata )")

recuo = " " * 8
bloco = [("    " + l if l.strip() else l) for l in linhas[ini:fim + 1]]
novo = [recuo + "try:"] + bloco + [
    recuo + "except Exception as erro:",
    recuo + "    print('AVISO: o servidor da KDE recusou a conexao (' + str(erro)[:200] + '). Usando so os pacotes guardados: ' + str(len(self.cachedPackages)))",
    recuo + "    if not self.cachedPackages:",
    recuo + "        raise",
    recuo + "    self.remotePackages = []",
    recuo + "    os.environ['KDECI_ALLOW_PACKAGE_OVERRIDE_BY_CACHE'] = '1'",
]
linhas[ini:fim + 1] = novo
open(caminho, "w", encoding="utf8", newline="\n").write("\n".join(linhas))
print("ok:", caminho)
