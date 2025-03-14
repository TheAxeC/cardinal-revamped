var birds = {
  "Arizona": "Cactus wren",
  "Hawaii": "Nēnē",
  "Ohio": "Northern Cardinal"
}

for (bird in birds) {
  System.print("The state bird of %(bird.key) is %(bird.value)")
}

for (state in birds.keys) {
  System.print("The state bird of %(state) is " + birds[state])
}

for (state in birds.values) {
  System.print("The state bird of %(state) is " + state)
}