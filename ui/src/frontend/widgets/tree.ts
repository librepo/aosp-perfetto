import m from 'mithril';

import {classNames} from '../classnames';
import {globals} from '../globals';

import {Icon} from './icon';
import {Spinner} from './spinner';
import {hasChildren} from './utils';

export enum TreeLayout {
  // Classic heirachical tree layout with no columnar alignment.
  // Example:
  // foo: bar
  //  ├ baz: qux
  //  └ quux: corge
  // grault: garply
  Tree = 'tree',

  // Heirachical tree layout but right values are horizontally aligned.
  // Example:
  // foo     bar
  //  ├ baz  qux
  //  └ quux corge
  // grault  garply
  Grid = 'grid',
}

interface TreeAttrs {
  // The style of layout.
  // Defaults to grid.
  layout?: TreeLayout;
  // If true, the tree will display no icons or chevrons.
  // Use this if the tree for trees with a single level and no icons, to remove
  // the empty whitespace on the left hand side.
  // Defaults to false.
  hideIcons?: boolean;
  // Space delimited class list applied to our tree element.
  className?: string;
}

export class Tree implements m.ClassComponent<TreeAttrs> {
  view({attrs, children}: m.Vnode<TreeAttrs>): m.Children {
    const {
      layout = TreeLayout.Grid,
      hideIcons = false,
      className = '',
    } = attrs;

    const classes = classNames(
        className,
        this.classNameForLayout(layout),
        hideIcons && 'pf-tree-no-icons',
    );

    return m('.pf-tree', {class: classes}, children);
  }

  private classNameForLayout(layout: TreeLayout) {
    switch (layout) {
      case TreeLayout.Grid:
        return 'pf-tree-layout-grid';
      case TreeLayout.Tree:
        return 'pf-tree-layout-tree';
      default:
        const unhandled: never = layout;
        throw new Error(`Unhandled case ${unhandled}`);
    }
  }
}

interface TreeNodeAttrs {
  // Content to display in the left hand column.
  // If omitted, this side will be blank.
  left?: m.Children;
  // Content to display in the right hand column.
  // If omitted, this side will be left blank.
  right?: m.Children;
  // Content to display in the right hand column when the node is collapsed.
  // If omitted, the value of `right` shall be shown when collapsed instead.
  // If the node has no children, this value is never shown.
  summary?: m.Children;
  // Whether this node is collapsed or not.
  // If omitted, collapsed state 'uncontrolled' - i.e. controlled internally.
  collapsed?: boolean;
  // Optional icon to show to the left of the text.
  // If this node contains children, this icon is ignored.
  icon?: string;
  // Called when the collapsed state is changed, mainly used in controlled mode.
  onCollapseChanged?: (collapsed: boolean, attrs: TreeNodeAttrs) => void;
}

export class TreeNode implements m.ClassComponent<TreeNodeAttrs> {
  private collapsed = false;
  view(vnode: m.CVnode<TreeNodeAttrs>): m.Children {
    return [
      m(
          '.pf-tree-node',
          this.renderLeft(vnode),
          this.renderRight(vnode),
          ),
      hasChildren(vnode) && this.renderChildren(vnode),
    ];
  }

  private renderLeft(vnode: m.CVnode<TreeNodeAttrs>) {
    const {
      attrs: {left},
    } = vnode;

    return m(
        '.pf-tree-cell.pf-tree-left',
        this.renderIcon(vnode),
        left,
    );
  }

  private renderRight(vnode: m.CVnode<TreeNodeAttrs>) {
    const {attrs: {right, summary}} = vnode;
    if (hasChildren(vnode) && this.isCollapsed(vnode)) {
      return m('.pf-tree-cell.pf-tree-right', summary ?? right);
    } else {
      return m('.pf-tree-cell.pf-tree-right', right);
    }
  }

  private renderChildren(vnode: m.CVnode<TreeNodeAttrs>) {
    const {children} = vnode;

    return m(
        '.pf-tree-children',
        {
          class: classNames(
              this.isCollapsed(vnode) && 'pf-tree-children-collapsed',
              ),
        },
        children,
    );
  }

  private renderIcon(vnode: m.Vnode<TreeNodeAttrs>) {
    // Render one of the following:
    // - Nothing (invisible icon)
    // - Icon
    // - Collapse/expand chevron
    if (hasChildren(vnode)) {
      const {attrs, attrs: {onCollapseChanged = () => {}}} = vnode;
      return m(Icon, {
        icon: 'expand_more',
        onclick: () => {
          this.collapsed = !this.isCollapsed(vnode);
          onCollapseChanged(this.collapsed, attrs);
          globals.rafScheduler.scheduleFullRedraw();
        },
        className: classNames(
            'pf-tree-icon',
            'pf-tree-chevron',
            this.isCollapsed(vnode) && 'pf-tree-chevron-collapsed',
            ),
      });
    } else {
      const {icon} = vnode.attrs;
      const hasIcon = icon !== undefined;
      const classes = classNames(
          'pf-tree-icon',
          (!hasIcon) && 'pf-tree-icon-blank',
      );
      return m(
          Icon,
          {icon: icon ?? 'check_indeterminate_small', className: classes});
    }
  }

  private isCollapsed({attrs}: m.Vnode<TreeNodeAttrs>): boolean {
    // If collapsed is omitted, use our local collapsed state instead.
    const {
      collapsed = this.collapsed,
    } = attrs;

    return collapsed;
  }
}

// Create a flat tree from a POJO
export function dictToTree(dict: {[key: string]: m.Child}): m.Children {
  const children: m.Child[] = [];
  for (const key of Object.keys(dict)) {
    children.push(m(TreeNode, {
      left: key,
      right: dict[key],
    }));
  }
  return m(Tree, {hideIcons: true}, children);
}

interface LazyTreeNodeAttrs {
  // Same as TreeNode (see above).
  left?: m.Children;
  // Same as TreeNode (see above).
  right?: m.Children;
  // Same as TreeNode (see above).
  icon?: string;
  // Same as TreeNode (see above).
  summary?: m.Children;
  // A callback to be called when the TreeNode is expanded, in order to fetch
  // child nodes.
  // The callback must return a promise to a function which returns m.Children.
  // The reason the promise must return a function rather than the actual
  // children is to avoid storing vnodes between render cycles, which is a bug
  // in Mithril.
  fetchData: () => Promise<() => m.Children>;
  // Whether to unload children on collapse.
  // Defaults to false, data will be kept in memory until the node is destroyed.
  unloadOnCollapse?: boolean;
}

// This component is a TreeNode which only loads child nodes when it's expanded.
// This allows us to represent huge trees without having to load all the data
// up front, and even allows us to represent infinite or recursive trees.
export class LazyTreeNode implements m.ClassComponent<LazyTreeNodeAttrs> {
  private collapsed: boolean = true;
  private renderChildren = this.renderSpinner;

  private renderSpinner(): m.Children {
    return m(TreeNode, {left: m(Spinner)});
  }

  view({attrs}: m.CVnode<LazyTreeNodeAttrs>): m.Children {
    const {
      left,
      right,
      icon,
      summary,
      fetchData,
      unloadOnCollapse = false,
    } = attrs;

    return m(
        TreeNode,
        {
          left,
          right,
          icon,
          summary,
          collapsed: this.collapsed,
          onCollapseChanged: (collapsed) => {
            if (collapsed) {
              if (unloadOnCollapse) {
                this.renderChildren = this.renderSpinner;
              }
            } else {
              fetchData().then((result) => {
                if (!this.collapsed) {
                  this.renderChildren = result;
                  globals.rafScheduler.scheduleFullRedraw();
                }
              });
            }
            this.collapsed = collapsed;
            globals.rafScheduler.scheduleFullRedraw();
          },
        },
        this.renderChildren());
  }
}
