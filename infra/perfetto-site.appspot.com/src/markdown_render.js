// Copyright (C) 2020 The Android Open Source Project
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

const marked = require('marked');
const argv = require('yargs').argv
var fs = require('fs');

const renderer = new marked.Renderer();
renderer.heading = function(text, level) {
  const escapedText = text.toLowerCase().replace(/[^\w]+/g, '-');

  return `
          <h${level}>
            <a name="${escapedText}" class="anchor" href="#${escapedText}">
              <span class="header-link"></span>
            </a>
            ${text}
          </h${level}>`;
};

const inFile = argv['i'];
const outFile = argv['o'];
if (inFile === undefined || outFile === undefined) {
  console.error('Must specify -i input_file -o out_file');
  process.exit(1);
}

const data = fs.readFileSync(inFile, 'utf8');
const html = marked(data, {renderer: renderer});
fs.writeFileSync(outFile, html);
process.exit(0);