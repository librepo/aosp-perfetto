import m from 'mithril';
import {
  ColumnDescriptor,
  numberColumn,
  stringColumn,
  Table,
  TableData,
} from '../../widgets/table';

// This file serves as an example of a table component present in the widgets
// showcase. Since table is somewhat complicated component that requires some
// setup spread across several declarations, all the necessary code resides in a
// separate file (this one) and provides a no-argument wrapper component that
// can be used in the widgets showcase directly.

interface ProgrammingLanguage {
  id: number;
  name: string;
  year: number;
}

const languagesList: ProgrammingLanguage[] = [
  {
    id: 1,
    name: 'TypeScript',
    year: 2012,
  },
  {
    id: 2,
    name: 'JavaScript',
    year: 1995,
  },
  {
    id: 3,
    name: 'Lean',
    year: 2013,
  },
];

const columns: ColumnDescriptor<ProgrammingLanguage>[] = [
  numberColumn('ID', (x) => x.id),
  stringColumn('Name', (x) => x.name),
  numberColumn('Year', (x) => x.year),
];

export class TableShowcase implements m.ClassComponent {
  data = new TableData(languagesList);

  view(): m.Child {
    return m(Table, {
      data: this.data,
      columns,
    });
  }
}
