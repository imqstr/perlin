import {world,system} from '@minecraft/server';
const location={x:5,y:80,z:5};
let dim, pending=false, since=0, retries=0;
const observations=[];
const collect=()=>dim.getEntities({type:'minecraft:item',location,maxDistance:8});
const run=system.runInterval(()=>{try{
 if(!dim)dim=world.getDimension('overworld');if(!dim.getBlock(location))return;
 if(observations.length===64){
  if(!pending){for(const e of collect())e.remove();dim.runCommand('loot spawn 5 80 5 loot "perlite_test/fishing_legacy"');since=system.currentTick;pending=true;return;}
  if(system.currentTick-since<2)return;
  const result=collect().map(e=>{const s=e.getComponent('minecraft:item').itemStack;return {item:s.typeId,count:s.amount,damage:s.getComponent('minecraft:durability')?.damage};}).sort((a,b)=>a.item.localeCompare(b.item));
  console.warn('AUTO_FISHING_LEGACY '+JSON.stringify(result));console.warn('AUTOMATION_DONE');system.clearRun(run);return;
 }
 if(!pending){if(!observations.length)dim.runCommand('fill 2 79 2 8 79 8 stone');for(const e of collect())e.remove();dim.runCommand('loot spawn 5 80 5 loot "gameplay/fishing/treasure"');since=system.currentTick;pending=true;return;}
 if(system.currentTick-since<2)return;
 const drops=collect();if(drops.length!==1)throw Error('treasure result count '+drops.length);
 const s=drops[0].getComponent('minecraft:item').itemStack,d=s.getComponent('minecraft:durability');let enchants=[];
 try{enchants=s.getComponent('minecraft:enchantable')?.getEnchantments()?.map(e=>({id:e.type.id,level:e.level}))||[];}catch(_){}
 observations.push({item:s.typeId,count:s.amount,damage:d?.damage,max:d?.maxDurability,enchants});drops[0].remove();pending=false;
 if(observations.length===64){console.warn('AUTO_FISHING_TREASURE '+JSON.stringify(observations));}
}catch(e){if(++retries%10===1)console.warn('AUTO_ERROR '+String(e));if(retries>50)system.clearRun(run);}},1);
