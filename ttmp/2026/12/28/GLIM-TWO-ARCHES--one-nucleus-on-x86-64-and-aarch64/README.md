# One nucleus on x86-64 and AArch64

This is the document workspace for ticket GLIM-TWO-ARCHES.

## Structure

- **design/**: Design documents and architecture notes
- **reference/**: Reference documentation and API contracts
- **playbooks/**: Operational playbooks and procedures
- **scripts/**: Utility scripts and automation
- **sources/**: External sources and imported documents
- **various/**: Scratch or meeting notes, working notes
- **archive/**: Optional space for deprecated or reference-only artifacts

## Getting Started

Use docmgr commands to manage this workspace:

- Add documents: `docmgr doc add --ticket GLIM-TWO-ARCHES --doc-type design-doc --title "My Design"`
- Import sources: `docmgr import file --ticket GLIM-TWO-ARCHES --file /path/to/doc.md`
- Update metadata: `docmgr meta update --ticket GLIM-TWO-ARCHES --field Status --value review`
