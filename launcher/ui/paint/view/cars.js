// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
// The 17 cars of the disc and their five factory paint jobs: [letter of the skin file <prefix>_<letter>_sk.rtt, car colour, skin colour, wheel colour]; the numbers are places in the lists below, 8 = the player's own colour.
export const CAR_COLORS = ['000000', '67676B', 'B8AEAE', '7A0202', 'A96403', 'CCAA00', '0E3321', '2B3461'];
export const SKIN_COLORS = ['FFFFFF', '000000', '910000', 'C27B12', 'DCDB1B', '105F1F', '104BA3', '0C3674'];
export const WHEEL_COLORS = ['AAAAAA', '232323', '951010', '103295', 'B4A300', 'FFFFFF', '2EAF61', '47042C'];
// The levels by the names the players know (order of the game's setup page, then the ones of the story). The program's table of 21 level files and the game's 21 names stand in the same order (view3d.md 11)
export const LEVELS = { suburbs: 'Sunsprings', park: 'Thrills and Spills Park', rooftops: 'LA Skyline', city: 'Diesel City', canals: "Watkyn's Harbor", chase: 'Diablo Pass', times: 'Metro Square', arena: 'Black Rock Stadium', stadium: 'The Killing Field', subboss: 'Brothers Grimm', desboss2: "Dead Man's Crossing", boss3: 'Final Boss' };
export const hex = s => [0, 2, 4].map(i => parseInt(s.slice(i, i + 2), 16) / 255), pickColor = (list, n, own = 'B8AEAE') => hex(list[n] || own);
export const CARS = {
  axel: { type: 921, title: 'Axel', paint: [['a', 8, 0, 5], ['u', 2, 1, 5], ['i', 8, 0, 2], ['g', 8, 0, 3], ['h', 8, 8, 1]] },
  crimson: { type: 901, title: 'Crimson Fury', paint: [['a', 3, 0, 5], ['u', 4, 8, 0], ['i', 8, 0, 2], ['g', 8, 0, 4], ['h', 8, 8, 1]] },
  darkside: { type: 900, title: 'Darkside', paint: [['a', 0, 0, 5], ['u', 8, 8, 2], ['i', 8, 0, 2], ['g', 8, 0, 5], ['h', 8, 8, 1]] },
  muscle: { type: 910, title: 'Death Warrant', paint: [['b', 4, 0, 5], ['u', 0, 0, 5], ['i', 8, 0, 2], ['g', 8, 0, 0], ['h', 8, 8, 1]] },
  semi: { type: 909, title: 'Juggernaut', paint: [['a', 8, 0, 5], ['u', 8, 8, 2], ['i', 8, 0, 2], ['g', 8, 0, 2], ['h', 8, 8, 1]] },
  towtruck: { type: 908, title: 'Junkyard Dog', paint: [['a', 8, 8, 0], ['u', 2, 0, 5], ['i', 8, 0, 2], ['g', 8, 0, 1], ['h', 8, 8, 1]] },
  esport: { type: 915, title: 'Kamikaze', paint: [['d', 1, 0, 5], ['u', 3, 0, 5], ['i', 8, 0, 2], ['g', 8, 0, 5], ['h', 8, 8, 1]] },
  ambu: { type: 917, title: 'Meat Wagon', paint: [['a', 2, 2, 5], ['u', 2, 2, 0], ['i', 8, 0, 2], ['g', 8, 0, 5], ['h', 8, 8, 1]] },
  suv: { type: 912, title: 'Outlaw', paint: [['c', 0, 0, 5], ['u', 8, 0, 5], ['i', 8, 0, 2], ['g', 8, 0, 0], ['h', 8, 8, 1]] },
  bullet: { type: 902, title: 'Reaper', paint: [['a', 2, 8, 5], ['u', 0, 0, 4], ['i', 8, 0, 2], ['g', 8, 0, 0], ['h', 8, 8, 1]] },
  roadboat: { type: 913, title: 'Road Boat', paint: [['a', 8, 0, 5], ['u', 2, 0, 0], ['i', 8, 0, 2], ['g', 8, 0, 0], ['h', 8, 8, 1]] },
  classic: { type: 914, title: 'Roadkill', paint: [['a', 8, 0, 5], ['b', 3, 3, 5], ['i', 8, 0, 2], ['g', 8, 0, 0], ['h', 8, 8, 1]] },
  hearse: { type: 919, title: 'Shadow', paint: [['a', 0, 2, 5], ['b', 8, 0, 7], ['i', 8, 0, 2], ['g', 8, 0, 5], ['h', 8, 8, 1]] },
  sweet: { type: 905, title: 'Sweet Tooth', paint: [['b', 2, 8, 5], ['u', 2, 7, 5], ['i', 8, 0, 2], ['g', 8, 0, 1], ['h', 8, 8, 1]] },
  heli: { type: 924, title: 'Talon', paint: [['a', 0, 0, 5], ['u', 0, 2, 2], ['i', 8, 0, 2], ['g', 8, 0, 3], ['h', 8, 8, 1]] },
  commvan: { type: 918, title: 'Vermin', paint: [['a', 8, 0, 5], ['u', 5, 8, 5], ['i', 8, 0, 2], ['g', 8, 0, 0], ['h', 8, 8, 1]] },
  tankcar: { type: 904, title: 'Warthog', paint: [['a', 1, 0, 5], ['u', 3, 0, 5], ['i', 8, 0, 2], ['g', 8, 0, 5], ['h', 8, 5, 1]] },
};
