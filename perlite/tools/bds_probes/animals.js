import {world,system} from '@minecraft/server';
let stage=0, retries=0, dim, sheep, cow, wolf, cat, tick;
const loc=(x,y,z)=>({x,y,z});
const interval=system.runInterval(()=>{try{
 if(!dim)dim=world.getDimension('overworld');if(!dim.getBlock(loc(5,80,5)))return;
 if(stage===0){
  sheep=dim.spawnEntity('minecraft:sheep',loc(5,80,5));cow=dim.spawnEntity('minecraft:cow',loc(7,80,5));wolf=dim.spawnEntity('minecraft:wolf',loc(9,80,5));cat=dim.spawnEntity('minecraft:cat',loc(11,80,5));
  sheep.triggerEvent('minecraft:ageable_grow_up');cow.triggerEvent('minecraft:entity_born');wolf.triggerEvent('minecraft:spawn_wild_adult');cat.triggerEvent('minecraft:spawn_wild_adult');
  tick=system.currentTick;stage++;return;
 }
 if(stage===1&&system.currentTick-tick>=3){
  const max=e=>e.getComponent('minecraft:health')?.effectiveMax;
  console.warn('AUTO_ANIMAL_INITIAL '+JSON.stringify([{cowBaby:cow.hasComponent('minecraft:is_baby'),sheepBaby:sheep.hasComponent('minecraft:is_baby'),wolfHealth:max(wolf),catHealth:max(cat)}]));
  sheep.triggerEvent('minecraft:on_sheared');cow.triggerEvent('minecraft:ageable_grow_up');wolf.triggerEvent('minecraft:on_tame');wolf.triggerEvent('minecraft:increase_max_health');cat.triggerEvent('minecraft:on_tame');tick=system.currentTick;stage++;return;
 }
 if(stage===2&&system.currentTick-tick>=3){
  const max=e=>e.getComponent('minecraft:health')?.effectiveMax;
  console.warn('AUTO_ANIMAL_TRANSFORM '+JSON.stringify([{cowBaby:cow.hasComponent('minecraft:is_baby'),sheared:sheep.hasComponent('minecraft:is_sheared'),wolfTamed:wolf.hasComponent('minecraft:is_tamed'),catTamed:cat.hasComponent('minecraft:is_tamed'),wolfHealth:max(wolf),catHealth:max(cat)}]));
  sheep.triggerEvent('minecraft:on_eat_block');tick=system.currentTick;stage++;return;
 }
 if(stage===3&&system.currentTick-tick>=3){
  console.warn('AUTO_ANIMAL_REGROW '+JSON.stringify([{sheared:sheep.hasComponent('minecraft:is_sheared')}]))
  console.warn('AUTOMATION_DONE');system.clearRun(interval);
 }
}catch(e){if(++retries%10===1)console.warn('AUTO_ERROR '+String(e));if(retries>100)system.clearRun(interval);}},1);
