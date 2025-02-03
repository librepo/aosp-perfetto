export class InputManager {
  private maxAttempts: number;
  private defaultValue: number;

  constructor() {
    this.maxAttempts = 3;
    this.defaultValue = 0;
  }

  async getUserInput(): Promise<number> {
    let attempts = 0;

    while (attempts < this.maxAttempts) {
      const input = prompt(
        `Enter targetID (Attempts left: ${this.maxAttempts - attempts}):`,
      );
      if (input !== null) {
        const checkId = Number(input);
        if (!isNaN(checkId)) {
          return checkId; // Valid ID found, return it
        } else {
          alert('Invalid number. Try again...');
        }
      }
      attempts++;
    }

    alert(`Max attempts reached. Using default value: ${this.defaultValue}`);
    return this.defaultValue;
  }

  async alertNoHits(availableTargets: Map<number, string>) {
    let message = 'Selected target had no hits in database!!\n';
    message += 'Available target IDs are:\n';
    availableTargets.forEach((id, name) => {
      message += `${id} : ${name}\n`;
    });

    // Show the message in an alert box
    alert(message);
  }
}
