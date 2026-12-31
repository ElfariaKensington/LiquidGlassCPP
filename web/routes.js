// Each entry is a suggested itinerary, with one stop per day.
const itineraries = [
  {
    id: "dolomites", name: "The Dolomites", region: "South Tyrol, Italy", category: "Nature",
    credit: "jagged-mountain-peaks-above-green-valley-hBqNu0-gMbg", crop: [.58,.32],
    alt: "Sunlit ridges and jagged peaks above the green valley of Seceda",
    intro: "Four days of alpine meadows, quiet lakes and mountain huts in the Italian Alps.",
    steps: [
      ["Ortisei", "Start with the painted houses of the village center and a stop at a woodcarving studio."],
      ["Seceda", "Spend the morning looking across the ridgeline, then linger over dumplings in a mountain hut."],
      ["Alpe di Siusi", "Leave an afternoon for the rolling meadows and the changing light on the Sassolungo peaks."],
      ["Lago di Braies", "End beside the lake, with a sketchbook or a camera for the reflections."]
    ]
  },
  {
    id: "kyoto", name: "Kyoto", region: "Kansai, Japan", category: "City",
    credit: "pagoda-and-cherry-blossoms-in-kyoto-japan-2Lk1L4PftXM", crop: [.57,.47],
    alt: "Yasaka Pagoda framed by cherry blossom and traditional wooden houses",
    intro: "Three unhurried days among temple gardens, tea houses and lantern-lit lanes.",
    steps: [
      ["Higashiyama", "Follow the lanes around Yasaka Pagoda and visit a small ceramics shop."],
      ["Arashiyama", "Pair the bamboo grove with the garden at Tenryu-ji and a riverside lunch."],
      ["Nishiki and Gion", "Taste a few market specialties before an evening among the lanterns of Gion."]
    ]
  },
  {
    id: "amalfi", name: "Amalfi Coast", region: "Campania, Italy", category: "Coast",
    credit: "positano-cliffside-buildings-and-beach-JmIpIVsaiEM", crop: [.50,.57],
    alt: "Colorful houses above the beach and small boats in Positano",
    intro: "A seaside week of lemon groves, fishing villages and long lunches overlooking the water.",
    steps: [
      ["Positano", "Settle into the hillside and spend the afternoon by the beach."],
      ["Praiano", "Visit the tiled church square and find a terrace for sunset."],
      ["Amalfi", "Wander from the old paper mills to the cathedral steps."],
      ["Atrani", "Make time for a slow lunch on the little piazza."],
      ["Ravello", "Look out to sea from the terraced gardens of Villa Rufolo."],
      ["Minori", "Finish with a lemon pastry and a last look along the coast."]
    ]
  },
  {
    id: "sahara", name: "The Sahara", region: "Merzouga, Morocco", category: "Nature",
    credit: "camel-caravan-on-vast-sand-dunes-5hEqi9etplw", crop: [.54,.62],
    alt: "A camel caravan crossing the warm ridges of the dunes",
    intro: "Two days on the edge of the dunes, from an oasis village to a night under the stars.",
    steps: [
      ["Merzouga", "Spend the afternoon in the village and meet a local guide for an evening in the dunes."],
      ["Erg Chebbi", "Watch dawn move over the sand, then return for tea and breakfast."]
    ]
  },
  {
    id: "iceland", name: "South Iceland", region: "South Coast, Iceland", category: "Nature",
    credit: "a-large-waterfall-LaF77hRnE5A", crop: [.5,.51],
    alt: "Waterfall cutting through soft green hills on the south coast of Iceland",
    intro: "Five days tracing black beaches, green headlands and waterfalls along the Atlantic.",
    steps: [
      ["Hveragerdi", "Start in the greenhouse town with a bakery stop and a visit to the local art museum."],
      ["Seljalandsfoss", "Take in the waterfall from the meadow as the light moves across the cliffs."],
      ["Skogar", "Pair the waterfall with an afternoon at the open-air museum."],
      ["Vik", "Spend a day around the village, with views of the black sand and the sea stacks."],
      ["Dyrholaey", "Close the trip with the lighthouse and a last wide view of the coast."]
    ]
  },
  {
    id: "madeira", name: "Madeira", region: "Madeira, Portugal", category: "Coast",
    credit: "the-sun-is-setting-over-the-ocean-and-rocks-zq_wTHSFV0g", crop: [.56,.54],
    alt: "Evening sun at the rocky eastern tip of Madeira",
    intro: "A long weekend of Atlantic headlands, hillside gardens and seaside villages.",
    steps: [
      ["Funchal", "Explore the old streets, then head up to the gardens in Monte."],
      ["Santana", "Look for the thatched cottages and stop for a bowl of tomato soup."],
      ["Canical", "Finish on the east coast with a view of the volcanic peninsula."]
    ]
  }
];
