// Copyright (C) 2022 The Android Open Source Project
//
// Licensed under the Apache License, Version 2.0 (the "License");
// you may not use this file except in compliance with the License.
// You may obtain a copy of the License at
//
//      http://www.apache.org/licenses/LICENSE-2.0
//
// Unless required by applicable law or agreed to in writing, software
// distributed under the License is distributed on an "AS IS" BASIS,
// WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
// See the License for the specific language governing permissions and
// limitations under the License.

function element(selector, ...children) {
  const parts = selector.split('.');
  if (parts.length === 0) {
    throw new Error(
        'Selector passed to element should be of a form tag.class1.class2');
  }

  const result = document.createElement(parts[0]);
  for (let i = 1; i < parts.length; i++) {
    result.classList.add(parts[i]);
  }
  for (const child of children) {
    if (typeof child === 'string') {
      const childNode = document.createTextNode(child);
      result.appendChild(childNode);
    } else {
      result.appendChild(child);
    }
  }
  return result;
}

async function loadDiffs() {
  const report = await fetch('report.txt');
  const response = await report.text();
  console.log(response);

  const container = document.querySelector('.container');
  container.innerHTML = '';

  const lines = response.split('\n');
  for (const line of lines) {
    const parts = line.split(';');
    if (parts.length !== 2) {
      console.warn(
          `Malformed line (expected two files separated via semicolon) ${
              line}!`);
      continue;
    }

    const [output, diff] = parts;
    const outputImage = element('img');
    outputImage.src = output;
    const diffImage = element('img');
    diffImage.src = diff;

    container.appendChild(element(
        'div.row',
        element('div.cell', output, element('div.image-wrapper', outputImage)),
        element('div.cell', diff, element('div.image-wrapper', diffImage))));
  }

  if (lines.length === 0) {
    container.appendChild(element('div', 'All good!'));
  }
}

document.addEventListener('DOMContentLoaded', () => {
  loadDiffs();
});
