SELECT slice.name AS currentSliceName, ancestor.name AS ancestorSliceName
FROM slice LEFT JOIN ancestor_stack(slice.stack_id) AS ancestor
ORDER BY slice.ts ASC, ancestor.ts ASC, slice.name ASC, ancestor.name ASC;
