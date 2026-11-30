// Comportamento da interface web da fechadura (versao 2).
// No firmware, este codigo vai embutido na pagina de src/esp32/fechadura_web/pagina.h.
// Polling: a cada 1,5 s a pagina pede GET /status (JSON) e redesenha porta, cartoes e log.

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
