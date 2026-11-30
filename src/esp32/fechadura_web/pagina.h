// Interface web da fechadura (cliente). Fica gravada na flash do ESP32 e é enviada em GET /.
// A página é fixa: os dados (porta, cartões, log) chegam por GET /status em JSON a cada 1,5 s,
// e os botões usam fetch() nas mesmas rotas POST de antes, sem recarregar a página.
#pragma once

const char PAGINA[] PROGMEM = R"rawliteral(<!DOCTYPE html>
<html lang="pt-br"><head><meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1">
<title>Fechadura RFID</title>
<style>
:root{--fundo:#0b1020;--card:#121a2e;--card2:#18223b;--borda:#24304d;--txt:#e6ebf5;--cinza:#8a97b3;
--azul:#5b8cff;--azul2:#7aa2ff;--verde:#22c55e;--verdeC:rgba(34,197,94,.14);--verm:#f87171;--vermC:rgba(248,113,113,.14);
--lar:#fbbf24;--larC:rgba(251,191,36,.14);--azC:rgba(91,140,255,.16)}
*{box-sizing:border-box}
html{background:var(--fundo)}
body{margin:0;min-height:100vh;font-family:system-ui,-apple-system,"Segoe UI",Roboto,sans-serif;background:radial-gradient(1200px 500px at 50% -200px,#1b2a55 0,var(--fundo) 60%) fixed;color:var(--txt)}
header{padding:20px 20px 8px}
header .top{max-width:960px;margin:auto;display:flex;justify-content:space-between;align-items:center;gap:12px;flex-wrap:wrap}
header h1{font-size:20px;margin:0;font-weight:700;letter-spacing:.2px}
header small{color:var(--cinza);font-size:13px}
.rede{font-size:13px;background:var(--card);border:1px solid var(--borda);padding:7px 12px;border-radius:999px;white-space:nowrap;color:var(--cinza)}
main{max-width:960px;margin:12px auto 40px;padding:0 16px;display:grid;gap:16px}
.card{background:var(--card);border:1px solid var(--borda);border-radius:16px;padding:20px}
.card h2{font-size:13px;text-transform:uppercase;letter-spacing:1.2px;color:var(--cinza);margin:0 0 14px;display:flex;justify-content:space-between;align-items:center;gap:8px}
.hero{display:flex;align-items:center;justify-content:space-between;gap:16px;flex-wrap:wrap;padding:26px}
.estado{display:flex;align-items:center;gap:18px}
.icone{width:64px;height:64px;border-radius:18px;display:grid;place-items:center;font-size:30px;transition:.3s}
.estado b{font-size:28px;display:block;letter-spacing:1px}
.estado span{color:var(--cinza);font-size:13px}
.trav .icone{background:var(--azC);box-shadow:0 0 0 1px var(--azul) inset}
.dest .icone{background:var(--verdeC);box-shadow:0 0 24px rgba(34,197,94,.45),0 0 0 1px var(--verde) inset}
.dest b{color:var(--verde);text-shadow:0 0 18px rgba(34,197,94,.5)}
.hero:has(.dest){border-color:rgba(34,197,94,.5)}
button{font:inherit;border:0;border-radius:12px;padding:10px 16px;cursor:pointer;font-weight:600;transition:.15s}
button:disabled{opacity:.4;cursor:default}
.btAbrir{background:linear-gradient(135deg,#5b8cff,#7c5cff);color:#fff;font-size:17px;padding:15px 30px;box-shadow:0 8px 24px rgba(91,140,255,.35)}
.btAbrir:hover:not(:disabled){transform:translateY(-1px);box-shadow:0 10px 28px rgba(91,140,255,.5)}
.sec{background:var(--card2);color:var(--azul2);border:1px solid var(--borda)}
.perigo{background:transparent;color:var(--verm);border:1px solid rgba(248,113,113,.4);padding:6px 12px;font-size:13px}
.perigo:hover{background:var(--vermC)}
.stats{display:grid;grid-template-columns:repeat(4,1fr);gap:12px}
.stat{background:var(--card);border:1px solid var(--borda);border-radius:14px;padding:14px 16px}
.stat span{font-size:12px;color:var(--cinza)} .stat b{display:block;font-size:24px;margin-top:4px;font-variant-numeric:tabular-nums}
.stat:nth-child(2) b{color:var(--verde)} .stat:nth-child(3) b{color:var(--verm)}
.duas{display:grid;grid-template-columns:1fr 1fr;gap:16px}
.ultimo{display:flex;align-items:center;justify-content:space-between;gap:10px;background:var(--card2);border:1px dashed var(--borda);border-radius:12px;padding:14px;margin-bottom:12px}
.ultimo code{font-size:18px;font-weight:700;color:var(--azul2);font-family:ui-monospace,Consolas,monospace}
.ultimo small{display:block;color:var(--cinza);font-size:12px}
input{font:inherit;width:100%;padding:11px 13px;border:1px solid var(--borda);background:var(--card2);color:var(--txt);border-radius:12px;margin-bottom:8px}
input::placeholder{color:#5f6b86}
input:focus{outline:2px solid var(--azul);border-color:transparent}
.lista{list-style:none;margin:0;padding:0}
.lista li{display:flex;justify-content:space-between;align-items:center;gap:8px;padding:10px 0;border-bottom:1px solid var(--borda)}
.lista li:last-child{border:0}
.lista code{color:var(--cinza);font-size:12px;font-family:ui-monospace,Consolas,monospace}
.vazio{color:var(--cinza);font-size:14px;padding:8px 0}
.filtros{display:flex;gap:6px;flex-wrap:wrap;margin-bottom:10px}
.filtros button{background:var(--card2);color:var(--cinza);padding:6px 12px;font-size:13px;border-radius:999px;border:1px solid var(--borda)}
.filtros button.on{background:var(--azul);color:#fff;border-color:var(--azul)}
.log li{justify-content:flex-start;align-items:flex-start}
.tag{font-size:11px;font-weight:700;padding:3px 8px;border-radius:6px;white-space:nowrap;min-width:82px;text-align:center;letter-spacing:.5px}
.L{background:var(--verdeC);color:var(--verde)} .N{background:var(--vermC);color:var(--verm)}
.A{background:var(--larC);color:var(--lar)} .C,.R,.S{background:var(--azC);color:var(--azul2)}
.log .h{color:var(--cinza);font-size:12px;white-space:nowrap;min-width:110px;font-family:ui-monospace,Consolas,monospace}
.log .x{font-size:14px;word-break:break-word}
#aviso{display:none;background:var(--larC);color:var(--lar);border:1px solid rgba(251,191,36,.4);padding:10px 14px;border-radius:12px;font-size:14px}
#toast{position:fixed;left:50%;bottom:24px;transform:translateX(-50%) translateY(120px);background:#fff;color:#0b1020;font-weight:600;
padding:12px 18px;border-radius:12px;font-size:14px;transition:.3s;max-width:90%;opacity:0;box-shadow:0 10px 30px rgba(0,0,0,.4)}
#toast.on{transform:translateX(-50%) translateY(0);opacity:1}
@media(max-width:700px){.stats{grid-template-columns:1fr 1fr}.duas{grid-template-columns:1fr}.log .h{min-width:0}
.log li{flex-wrap:wrap}.btAbrir{width:100%}}
</style></head><body>
<header><div class="top">
  <div><h1>🔐 Fechadura eletrônica RFID</h1><small>Painel de administração · ESP32</small></div>
  <div class="rede" id="rede">conectando…</div>
</div></header>
<main>
  <div id="aviso">⚠️ Sem resposta da fechadura. Tentando de novo…</div>

  <section class="card hero">
    <div class="estado trav" id="estado">
      <div class="icone" id="icone">🔒</div>
      <div><b id="porta">TRAVADA</b><span id="sub">Aproxime um cartão autorizado do leitor</span></div>
    </div>
    <button class="btAbrir" id="btAbrir">Abrir porta</button>
  </section>

  <section class="stats">
    <div class="stat"><span>Cartões cadastrados</span><b id="sCart">–</b></div>
    <div class="stat"><span>Liberados no log</span><b id="sLib">–</b></div>
    <div class="stat"><span>Negados no log</span><b id="sNeg">–</b></div>
    <div class="stat"><span>Ligado há</span><b id="sUp">–</b></div>
  </section>

  <div class="duas">
    <section class="card">
      <h2>Cadastrar cartão</h2>
      <div class="ultimo">
        <div><small>Último cartão lido</small><code id="ultimo">nenhum</code><small id="ultimoHa"></small></div>
        <button class="sec" id="btUsar">Usar este</button>
      </div>
      <form id="fCad">
        <input id="uid" name="uid" placeholder="UID do cartão (ex.: 02 DD 80 05)" required>
        <input id="nome" name="nome" placeholder="Nome do dono" maxlength="30" required>
        <button class="btAbrir" style="font-size:15px;padding:11px 18px;width:100%">Cadastrar cartão</button>
      </form>
    </section>
    <section class="card">
      <h2>Cartões autorizados</h2>
      <ul class="lista" id="cartoes"></ul>
    </section>
  </div>

  <section class="card">
    <h2>Log de acessos <button class="perigo" id="btLimpar">Limpar log</button></h2>
    <div class="filtros" id="filtros">
      <button data-f="" class="on">Todos</button><button data-f="L">Liberados</button>
      <button data-f="N">Negados</button><button data-f="CRSA">Sistema</button>
    </div>
    <ul class="lista log" id="log"></ul>
    <small style="color:var(--cinza)">O log fica gravado na memória flash e continua aqui depois de reiniciar o ESP32.</small>
  </section>
</main>
<div id="toast"></div>
<script>
const $ = id => document.getElementById(id);
const NOMES = {L:'LIBERADO', N:'NEGADO', C:'CADASTRO', R:'REMOÇÃO', S:'SISTEMA', A:'ALERTA'};
let dados = null, filtro = '';

function toast(msg){ const t=$('toast'); t.textContent=msg; t.classList.add('on'); clearTimeout(t.h); t.h=setTimeout(()=>t.classList.remove('on'),2600); }
function tempo(s){ if(s<60) return s+' s'; if(s<3600) return Math.floor(s/60)+' min'; return Math.floor(s/3600)+' h '+Math.floor(s%3600/60)+' min'; }
function el(tag, cls, txt){ const e=document.createElement(tag); if(cls) e.className=cls; if(txt!=null) e.textContent=txt; return e; }

// Envia um POST para a rota. 303 = deu certo (o servidor manda voltar para "/").
async function enviar(rota, campos){
  const r = await fetch(rota, {method:'POST', body:new URLSearchParams(campos||{}), redirect:'manual'});
  if (r.type==='opaqueredirect' || r.ok) return true;
  toast('⚠️ ' + await r.text()); return false;
}

function desenhar(d){
  dados = d;
  const aberta = d.porta==='DESTRAVADA';
  $('estado').className = 'estado ' + (aberta?'dest':'trav');
  $('icone').textContent = aberta?'🔓':'🔒';
  $('porta').textContent = d.porta;
  $('sub').textContent = aberta?'Fechadura energizada: pode abrir a porta':'Aproxime um cartão autorizado do leitor';
  $('btAbrir').disabled = aberta;
  $('rede').textContent = d.wifi ? '📶 '+d.ip+' · sinal '+d.wifi+' dBm' : '📵 sem Wi-Fi';

  $('sCart').textContent = d.cartoes.length + ' / 20';
  $('sLib').textContent = d.log.filter(e=>e.t==='L').length;
  $('sNeg').textContent = d.log.filter(e=>e.t==='N').length;
  $('sUp').textContent = tempo(d.ligado);

  $('ultimo').textContent = d.ultimo || 'nenhum';
  $('ultimoHa').textContent = d.ultimoHa>=0 ? 'lido há '+tempo(d.ultimoHa) : 'aproxime um cartão do leitor';

  const lc = $('cartoes'); lc.innerHTML='';
  if (!d.cartoes.length) lc.append(el('li','vazio','Nenhum cartão cadastrado'));
  d.cartoes.forEach(c=>{
    const li=el('li'), info=el('div');
    info.append(el('div',null,c.nome), el('code',null,c.uid));
    const b=el('button','perigo','Apagar');
    b.onclick=async()=>{ if(confirm('Apagar o cartão de '+c.nome+'?') && await enviar('/apagar',{uid:c.uid})){ toast('Cartão de '+c.nome+' removido'); atualizar(); } };
    li.append(info,b); lc.append(li);
  });

  const ll = $('log'); ll.innerHTML='';
  const itens = d.log.filter(e=>!filtro || filtro.includes(e.t));
  if (!itens.length) ll.append(el('li','vazio','Sem registros'));
  itens.forEach(e=>{
    const li=el('li'); li.append(el('span','tag '+e.t,NOMES[e.t]||e.t), el('span','h',e.h), el('span','x',e.x.replace(/^(LIBERADO|NEGADO) - /,'')));
    ll.append(li);
  });
}

// Polling: o HTTP não deixa o servidor avisar sozinho, então a página pergunta a cada 1,5 s
async function atualizar(){
  try{
    const r = await fetch('/status', {cache:'no-store'});
    if(!r.ok) throw 0;
    desenhar(await r.json());
    $('aviso').style.display='none';
  }catch(e){ $('aviso').style.display='block'; }
}

$('btAbrir').onclick = async()=>{ if(await enviar('/abrir')){ toast('🔓 Porta destravada'); atualizar(); } };
$('btUsar').onclick = ()=>{ if(dados && dados.ultimo){ $('uid').value=dados.ultimo; $('nome').focus(); } else toast('Aproxime um cartão do leitor primeiro'); };
$('fCad').onsubmit = async ev=>{
  ev.preventDefault();
  if(await enviar('/cadastrar',{uid:$('uid').value, nome:$('nome').value})){
    toast('✅ Cartão de '+$('nome').value+' cadastrado'); $('fCad').reset(); atualizar();
  }
};
$('btLimpar').onclick = async()=>{ if(confirm('Apagar todo o log de acessos?') && await enviar('/limpar-log')){ toast('Log apagado'); atualizar(); } };
$('filtros').onclick = ev=>{
  if(!ev.target.dataset) return; if(ev.target.tagName!=='BUTTON') return;
  filtro = ev.target.dataset.f; [...$('filtros').children].forEach(b=>b.classList.toggle('on', b===ev.target));
  if(dados) desenhar(dados);
};
atualizar(); setInterval(atualizar, 1500);
</script></body></html>)rawliteral";
